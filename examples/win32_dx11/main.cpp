#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_5.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <aurelia.hpp>
#include <cstdio>
#include <Aurelia/Renderer/D3D11/effect_backend.hpp>
#include "demo_ui.hpp"
#include "backdrop.hpp"
#include "svg_gallery.hpp"
#include <Aurelia/Extensions/SVG/D3D11/texture.hpp>
#include <optional>
#include <algorithm>
#include <array>
#include <functional>
#include <exception>
#include <utility>
#include <cstdint>
#include <cmath>
#include <cfloat>
#include <filesystem>
#include <cwchar>
#include <string>
#include <fstream>
#include <vector>

// imgui_impl_win32.h deliberately leaves this declaration to the application.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {
ID3D11Device* device = nullptr;
ID3D11DeviceContext* deviceContext = nullptr;
IDXGISwapChain* swapChain = nullptr;
ID3D11RenderTargetView* mainRtv = nullptr;
UINT pendingWidth = 0, pendingHeight = 0;
UINT swapFlags = 0;
HANDLE frameReady = nullptr;
bool tearingSupported = false;
bool modalSizing = false;
bool mainHidden = true;
constexpr UINT_PTR redrawTimer = 1;
const std::function<void(bool)>* redraw = nullptr;
bool recordInput = false;
struct InputStamp { LONGLONG dispatched = 0, posted = 0; bool replay = false; };
// Only the explicit timing fixture accepts synthetic slider events.
constexpr UINT replayMouseMessage = WM_APP + 42;
struct ReplayInput { InputStamp stamp; float fraction; UINT action; };
std::array<ReplayInput,32> replayEvents{};
std::size_t replayCount = 0;
bool replayEnabled = false;
InputStamp newestInput;
LONGLONG telemetryFrequency = 0;
Aurelia::Renderer::Extent renderSize{};
float windowScale = 1.0f;

LONGLONG qpc() {
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return counter.QuadPart;
}

// Profiling is opt-in. Bracket submitted GPU work without spanning CPU UI
// construction, the message pump, or either swap chain's Present.
enum class GpuPass : unsigned { Main, Secondary, Effects, Acquire, Count };

class GpuTiming {
public:
    bool open() {
        output_.open("aurelia-gpu-timing.csv");
        if (!output_) return false;
        output_ << "frame,pass,gpu_ms\n";
        for (auto& sample : samples_)
            if (!create(D3D11_QUERY_TIMESTAMP_DISJOINT,sample.frequency) ||
                !create(D3D11_QUERY_TIMESTAMP,sample.first) ||
                !create(D3D11_QUERY_TIMESTAMP,sample.last)) return false;
        return true;
    }
    void begin(long frame, GpuPass pass) {
        const auto index = static_cast<unsigned>(pass);
        auto& sample = samples_[(frame % 32)*passCount+index];
        if (sample.pending) return;
        sample.frame = frame;
        sample.pass = index;
        active_ = &sample;
        deviceContext->Begin(sample.frequency.Get());
        deviceContext->End(sample.first.Get());
    }
    void end() {
        if (!active_) return;
        deviceContext->End(active_->last.Get());
        deviceContext->End(active_->frequency.Get());
        active_->pending = true;
        active_ = nullptr;
    }
    void collect() {
        for (auto& sample : samples_) {
            if (!sample.pending) continue;
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT frequency{};
            UINT64 first = 0, last = 0;
            if (!read(sample.frequency,frequency) || !read(sample.first,first) || !read(sample.last,last)) continue;
            sample.pending = false;
            if (!frequency.Disjoint && frequency.Frequency && last >= first)
                output_ << sample.frame << ',' << sample.pass << ',' << (double(last-first)*1000.0/frequency.Frequency) << '\n';
        }
    }
private:
    using Query = Microsoft::WRL::ComPtr<ID3D11Query>;
    struct Sample {
        Query frequency, first, last;
        long frame = 0;
        unsigned pass = 0;
        bool pending = false;
    };
    static bool create(D3D11_QUERY kind, Query& query) {
        const D3D11_QUERY_DESC description{kind,0};
        return SUCCEEDED(device->CreateQuery(&description,query.GetAddressOf()));
    }
    template<class T>
    static bool read(const Query& query, T& data) {
        return deviceContext->GetData(query.Get(),&data,sizeof(data),D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
    }
    static constexpr auto passCount = static_cast<unsigned>(GpuPass::Count);
    std::array<Sample,32*passCount> samples_{};
    Sample* active_ = nullptr;
    std::ofstream output_;
};

void releaseRenderTarget() {
    if (mainRtv) { mainRtv->Release(); mainRtv = nullptr; }
}

bool createRenderTarget() {
    ID3D11Texture2D* backBuffer = nullptr;
    if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)))) return false;
    D3D11_TEXTURE2D_DESC description{};
    backBuffer->GetDesc(&description);
    renderSize = {description.Width,description.Height};
    const HRESULT result = device->CreateRenderTargetView(backBuffer, nullptr, &mainRtv);
    backBuffer->Release();
    return SUCCEEDED(result);
}

void cleanupDevice() {
    releaseRenderTarget();
    if (frameReady) { CloseHandle(frameReady); frameReady = nullptr; }
    swapFlags = 0;
    tearingSupported = false;
    if (swapChain) { swapChain->Release(); swapChain = nullptr; }
    if (deviceContext) { deviceContext->Release(); deviceContext = nullptr; }
    if (device) { device->Release(); device = nullptr; }
}

bool createDevice(HWND hwnd, bool warp, bool legacy, bool waitable) {
    using Microsoft::WRL::ComPtr;
    const auto driver = warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    if (!legacy && SUCCEEDED(D3D11CreateDevice(nullptr,driver,nullptr,0,levels,2,D3D11_SDK_VERSION,
                                              &device,nullptr,&deviceContext))) {
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(dxgi.GetAddressOf()))) &&
            SUCCEEDED(dxgi->GetAdapter(adapter.GetAddressOf())) &&
            SUCCEEDED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) {
            ComPtr<IDXGIFactory5> factory5;
            BOOL supported = FALSE;
            if (SUCCEEDED(factory.As(&factory5)))
                factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,&supported,sizeof(supported));
            DXGI_SWAP_CHAIN_DESC1 description{};
            description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            description.SampleDesc.Count = 1;
            description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            description.BufferCount = 2;
            description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
            description.Flags = supported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
            ComPtr<IDXGISwapChain1> flip;
            if (waitable) description.Flags |= DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
            HRESULT made = factory->CreateSwapChainForHwnd(device,hwnd,&description,nullptr,nullptr,flip.GetAddressOf());
            if (FAILED(made) && waitable) {
                description.Flags &= ~DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
                made = factory->CreateSwapChainForHwnd(device,hwnd,&description,nullptr,nullptr,flip.ReleaseAndGetAddressOf());
            }
            if (SUCCEEDED(made)) {
                swapFlags = description.Flags;
                tearingSupported = supported != FALSE;
                if (swapFlags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) {
                    ComPtr<IDXGISwapChain2> pacing;
                    if (SUCCEEDED(flip.As(&pacing)) && SUCCEEDED(pacing->SetMaximumFrameLatency(1)))
                        frameReady = pacing->GetFrameLatencyWaitableObject();
                }
                factory->MakeWindowAssociation(hwnd,DXGI_MWA_NO_ALT_ENTER);
                swapChain = flip.Detach();
                if (createRenderTarget()) return true;
            }
        }
        cleanupDevice();
    }

    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = hwnd;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL createdLevel{};
    const HRESULT result = D3D11CreateDeviceAndSwapChain(
        nullptr, driver, nullptr, 0, levels, 2,
        D3D11_SDK_VERSION, &desc, &swapChain, &device, &createdLevel, &deviceContext);
    if (FAILED(result)) { cleanupDevice(); return false; }
    if (!createRenderTarget()) { cleanupDevice(); return false; }
    return true;
}

// Save the actual DX11 back buffer before Present, including on a hidden window.
bool saveCapture() {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Texture2D> buffer, staging;
    if (FAILED(swapChain->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf())))) return false;
    D3D11_TEXTURE2D_DESC desc{};
    buffer->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = desc.MiscFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device->CreateTexture2D(&desc,nullptr,staging.GetAddressOf()))) return false;
    std::vector<unsigned char> line(std::size_t(desc.Width)*4);
    std::ofstream out("aurelia-capture.bmp",std::ios::binary);
    if (!out) return false;
    BITMAPFILEHEADER file{};
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(file)+sizeof(BITMAPINFOHEADER);
    file.bfSize = file.bfOffBits + desc.Width*desc.Height*4;
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = static_cast<LONG>(desc.Width);
    info.biHeight = -static_cast<LONG>(desc.Height);
    info.biPlanes = 1;
    info.biBitCount = 32;
    out.write(reinterpret_cast<const char*>(&file),sizeof(file));
    out.write(reinterpret_cast<const char*>(&info),sizeof(info));
    deviceContext->CopyResource(staging.Get(),buffer.Get());
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(deviceContext->Map(staging.Get(),0,D3D11_MAP_READ,0,&map))) return false;
    for (UINT y=0; y<desc.Height; ++y) {
        const auto* rgba = static_cast<const unsigned char*>(map.pData)+std::size_t(y)*map.RowPitch;
        for (std::size_t x=0; x<line.size(); x+=4) {
            line[x] = rgba[x+2];
            line[x+1] = rgba[x+1];
            line[x+2] = rgba[x];
            line[x+3] = 255;
        }
        out.write(reinterpret_cast<const char*>(line.data()),line.size());
    }
    deviceContext->Unmap(staging.Get(),0);
    out.flush();
    return bool(out);
}

// Read back the blurred impulse and check that it spreads to neighboring pixels.
bool blurReadbackSmoke(Aurelia::Renderer::D3D11::BlurResources& blur,
                       std::string& error) {
    constexpr UINT width = 17;
    std::array<std::uint32_t, width * width> image{};
    image.fill(0xff000000u);
    image[8*width+8] = 0xffffffffu;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width; desc.Height = width;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA initial{};
    initial.pSysMem = image.data(); initial.SysMemPitch = width * 4;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> source;
    HRESULT hr = device->CreateTexture2D(&desc,&initial,texture.GetAddressOf());
    if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(texture.Get(),nullptr,source.GetAddressOf());
    if (FAILED(hr)) { error = "Aurelia smoke: impulse texture allocation failed"; return false; }

    deviceContext->OMSetRenderTargets(1, &mainRtv, nullptr);
    if (!blur.execute(deviceContext,source.Get(),{width,width},3.0f,1,error)) return false;
    ID3D11RenderTargetView* restored = nullptr;
    deviceContext->OMGetRenderTargets(1,&restored,nullptr);
    const bool stateRestored = restored == mainRtv;
    if (restored) restored->Release();
    if (!stateRestored) { error = "Aurelia smoke: OM render target not restored"; return false; }

    D3D11_TEXTURE2D_DESC readDesc{};
    blur.outputTexture()->GetDesc(&readDesc);
    readDesc.Usage = D3D11_USAGE_STAGING;
    readDesc.BindFlags = 0;
    readDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    readDesc.MiscFlags = 0;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> readback;
    if (FAILED(device->CreateTexture2D(&readDesc,nullptr,readback.GetAddressOf()))) {
        error = "Aurelia smoke: readback allocation failed"; return false;
    }
    deviceContext->CopyResource(readback.Get(),blur.outputTexture());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(deviceContext->Map(readback.Get(),0,D3D11_MAP_READ,0,&mapped))) {
        error = "Aurelia smoke: GPU readback failed"; return false;
    }
    const auto pixel = [&](UINT x, UINT y) -> unsigned {
        const auto* row = static_cast<const unsigned char*>(mapped.pData) + y*mapped.RowPitch;
        return row[x*4];
    };
    const unsigned center = pixel(8,8), neighbor = pixel(9,8), outside = pixel(0,0);
    deviceContext->Unmap(readback.Get(),0);
    const auto weights = Aurelia::Renderer::gaussianWeights(3.0f);
    const auto expected = static_cast<int>(std::lround(255.0f*weights[0]*weights[0]));
    if (center == 0 || neighbor == 0 || outside != 0 ||
        std::abs(static_cast<int>(center)-expected)>4) {
        error = "Aurelia smoke: blurred GPU pixels do not match Gaussian impulse";
        return false;
    }
    return true;
}

LRESULT WINAPI windowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    // The platform backend must receive input before the application's handler.
    if (msg == replayMouseMessage && replayEnabled) {
        const auto now = qpc();
        const auto posted = static_cast<LONGLONG>(wparam);
        if (replayCount < replayEvents.size() && posted > 0 && posted <= now &&
            now-posted <= 2*telemetryFrequency && HIWORD(lparam) <= 2) {
            replayEvents[replayCount++] = {{now,posted,true},
                (std::min)(1.0f,LOWORD(lparam)/10000.0f),HIWORD(lparam)};
        }
        return 0;
    }
    if (recordInput && (msg == WM_MOUSEMOVE || msg == WM_NCMOUSEMOVE || msg == WM_MOUSEWHEEL ||
                        msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || msg == WM_KEYDOWN)) {
        const auto now = qpc();
        // The Win32 queue timestamp is millisecond resolution. SendMessage paths
        // can have no matching queued event, so treat obviously stale ages as absent.
        const auto age = GetTickCount() - static_cast<DWORD>(GetMessageTime());
        newestInput = {now,age <= 2000 ? now - telemetryFrequency*age/1000 : 0};
    }
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hwnd,msg,wparam,lparam)) return true;
    switch (msg) {
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
        info->ptMinTrackSize = {760, 480};
        return 0;
    }
    case WM_ENTERSIZEMOVE:
        modalSizing = true;
        SetTimer(hwnd,redrawTimer,10,nullptr);
        return 0;
    case WM_EXITSIZEMOVE:
        KillTimer(hwnd,redrawTimer);
        modalSizing = false;
        return 0;
    case WM_TIMER:
        if (wparam == redrawTimer && modalSizing && redraw) {
            (*redraw)(true);
            return 0;
        }
        break;
    case WM_DPICHANGED: {
        windowScale = static_cast<float>(LOWORD(wparam))/USER_DEFAULT_SCREEN_DPI;
        const auto& rect = *reinterpret_cast<const RECT*>(lparam);
        SetWindowPos(hwnd,nullptr,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,
                     SWP_NOACTIVATE | SWP_NOZORDER);
        return 0;
    }
    case WM_WINDOWPOSCHANGED: {
        const auto& pos = *reinterpret_cast<const WINDOWPOS*>(lparam);
        if (pos.flags & (SWP_SHOWWINDOW | SWP_HIDEWINDOW))
            mainHidden = !IsWindowVisible(hwnd);
        // DefWindowProc still needs to dispatch WM_SIZE and WM_MOVE.
        break;
    }
    case WM_SIZE:
        if (wparam != SIZE_MINIMIZED && swapChain) {
            pendingWidth = LOWORD(lparam);
            pendingHeight = HIWORD(lparam);
            if (modalSizing && redraw && pendingWidth && pendingHeight &&
                (pendingWidth != renderSize.width || pendingHeight != renderSize.height))
                (*redraw)(true);
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((wparam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default: break;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int) {
    const auto has = [commandLine](const wchar_t* flag) {
        return commandLine && std::wcsstr(commandLine,flag);
    };
    const auto number = [commandLine](const wchar_t* flag, long fallback) {
        const auto* value = commandLine ? std::wcsstr(commandLine,flag) : nullptr;
        return value ? std::wcstol(value+std::wcslen(flag),nullptr,10) : fallback;
    };
    const bool captureMode = has(L"--capture");
    const bool pipelineHud = has(L"--pipeline-hud");
    const int captureAt = static_cast<int>((std::clamp)(number(L"--frame=",45),1L,180L));
    const int capturePage = has(L"--workspace") ? 11 : has(L"--productivity") ? 12 :
        static_cast<int>((std::clamp)(number(L"--page=",0),0L,12L));
    const float uiScale = static_cast<float>((std::clamp)(number(L"--dpi=",100),80L,200L))/100.0f;
    const bool compact = has(L"--compact");
    int windowWidth = compact ? 860 : 1150;
    int windowHeight = compact ? 620 : 740;
    const bool showSvg = has(L"--svg-gallery");
    if (showSvg && captureMode && !compact) {
        windowWidth = (std::max)(windowWidth, static_cast<int>(1120 * uiScale));
        windowHeight = (std::max)(windowHeight, static_cast<int>(620 * uiScale));
    }
    const bool hover = has(L"--hover") || has(L"--pressed");
    const bool pressed = has(L"--pressed");
    const bool scrollCapture = has(L"--scroll");
    const bool smokeMode = commandLine && std::wcsstr(commandLine, L"--smoke") != nullptr;
    const bool blurEnabled = !commandLine || !std::wcsstr(commandLine,L"--no-blur");
    ImGui_ImplWin32_EnableDpiAwareness();
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"AureliaDemo";
    if (!RegisterClassExW(&wc)) return 1;
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"Aurelia Component Gallery", WS_OVERLAPPEDWINDOW,
                              100, 100, windowWidth, windowHeight, nullptr, nullptr, instance, nullptr);
    if (!hwnd) { UnregisterClassW(wc.lpszClassName, instance); return 1; }
    if (!createDevice(hwnd,has(L"--warp"),has(L"--legacy-swap-chain"),!has(L"--no-frame-wait"))) {
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, instance);
        return 1;
    }
    windowScale = ImGui_ImplWin32_GetDpiScaleForHwnd(hwnd);
    // Cache the blurred texture behind the UI; the scene itself is an ImGui background image.
    Aurelia::Renderer::D3D11::BlurResources blurResources;
    DemoBackdrop scene;
    std::string effectError;
    bool shadersReady = blurEnabled && blurResources.initialize(
        device, Aurelia::Renderer::D3D11::executableShaderPath(), effectError);
    if (blurEnabled && !shadersReady) OutputDebugStringA(effectError.c_str());
    if (smokeMode && blurEnabled) {
        std::string error;
        const auto plan = Aurelia::Renderer::makeBlurPlan(
            {800, 600}, {Aurelia::Renderer::BlurSource::Backdrop, {0, 0, 800, 600}});
        if (!shadersReady ||
            !blurResources.resize(plan.scratchSize, error) ||
            !blurResources.updateConstants(deviceContext, plan.scratchSize,
                Aurelia::Renderer::D3D11::Axis::Horizontal, 3.0f, error) ||
            !blurResources.updateConstants(deviceContext, plan.scratchSize,
                Aurelia::Renderer::D3D11::Axis::Vertical, 3.0f, error) ||
            !blurResources.ready() || !blurResources.target(0) || !blurResources.target(1) ||
            !blurResources.source(0) || !blurResources.source(1)) {
            OutputDebugStringA(shadersReady ? error.c_str() : effectError.c_str());
            cleanupDevice();
            DestroyWindow(hwnd);
            UnregisterClassW(wc.lpszClassName, instance);
            return 4;
        }
        // Same-size resize must reuse the two GPU allocations.
        auto* original = blurResources.target(0);
        const bool rejectedBadSize = !blurResources.resize({0,0}, error);
        if (!rejectedBadSize || blurResources.target(0) != original ||
            !blurResources.resize(plan.scratchSize, error) || blurResources.target(0) != original) {
            OutputDebugStringA("Aurelia FX: texture cache reallocated unexpectedly");
            blurResources.release();
            cleanupDevice();
            DestroyWindow(hwnd);
            UnregisterClassW(wc.lpszClassName, instance);
            return 5;
        }
        // A failed hot reload must not destroy an already functioning backend.
        auto* previousShader = blurResources.vertexShader();
        if (blurResources.initialize(device,L"missing_aurelia_blur_shader.hlsl",error) ||
            !blurResources.ready() || blurResources.vertexShader() != previousShader ||
            blurResources.target(0) != original) {
            OutputDebugStringA("Aurelia FX: failed shader reload discarded valid resources");
            blurResources.release();
            cleanupDevice();
            DestroyWindow(hwnd);
            UnregisterClassW(wc.lpszClassName,instance);
            return 9;
        }
        if (!blurReadbackSmoke(blurResources,error)) {
            OutputDebugStringA(error.c_str());
            blurResources.release();
            cleanupDevice();
            DestroyWindow(hwnd);
            UnregisterClassW(wc.lpszClassName,instance);
            return 8;
        }
    }
    if (!smokeMode && !captureMode) {
        ShowWindow(hwnd, SW_SHOWDEFAULT);
        mainHidden = !IsWindowVisible(hwnd);
        UpdateWindow(hwnd);
    }

    IMGUI_CHECKVERSION();
    Aurelia::AureliaContext ui;
    ui.initialize();
    ImGui::SetCurrentContext(ui.imguiContext());
    ImGui::StyleColorsDark();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    const auto workspace = ui.supportedWorkspaceFeatures();
    ui.setWorkspaceFeatures({workspace.docking && !has(L"--no-docking"),
                             workspace.multiViewport && has(L"--viewports")});
#ifdef IMGUI_HAS_VIEWPORT
    if (ui.workspaceFeatures().multiViewport && has(L"--no-auto-merge"))
        ImGui::GetIO().ConfigViewportsNoAutoMerge = true;
#endif
    ImGui::GetStyle().WindowPadding = {12, 12};
    ImGui::GetStyle().ItemSpacing = {8, 8};
    ImGui::GetStyle().WindowRounding = 0.0f;
    ImGui::GetStyle().WindowBorderSize = 0.0f;
    ImGui::GetStyle().Colors[ImGuiCol_WindowBg] = ImVec4{0.06f,0.075f,0.11f,1.0f};

    const bool loadedSystemFonts = !(captureMode && has(L"--audit-default-font")) &&
                                   ui.fonts().loadSystemFonts(*ImGui::GetIO().Fonts);
    (void)loadedSystemFonts; // Falls back to ImGui's default font if Segoe UI is absent.
    // Merge an installed font without redistributing it. The atlas owns the result.
    if (ImFont* body = ui.fonts().get(Aurelia::FontRole::Body)) {
        wchar_t windows[MAX_PATH]{};
        if (const UINT length = GetWindowsDirectoryW(windows,MAX_PATH); length > 0 && length < MAX_PATH) {
            const auto font = std::filesystem::path(windows) / "Fonts" / "meiryo.ttc";
            std::error_code ec;
            if (std::filesystem::exists(font,ec)) {
                ImFontConfig fallback{};
                fallback.MergeMode = true;
                fallback.DstFont = body;
                ImGui::GetIO().Fonts->AddFontFromFileTTF(font.string().c_str(),14,&fallback);
            }
        }
    }
    const bool platformReady = ImGui_ImplWin32_Init(hwnd);
    const bool rendererReady = platformReady && ImGui_ImplDX11_Init(device, deviceContext);
    if (!rendererReady) {
        if (platformReady) ImGui_ImplWin32_Shutdown();
        ui.shutdown();
        blurResources.release();
        cleanupDevice();
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, instance);
        return 1;
    }

    int smokeExitCode = 0;
    {
        Aurelia::Theme demoTheme = ui.theme();
        demoTheme.colors.panel = IM_COL32(21, 25, 40, 225);
        ui.setTheme(demoTheme);
        DemoUI demo;
        std::optional<SvgGallery> svgGallery;
        demo.requestSvg(showSvg);
        demo.requestInspector(has(L"--inspector"));
        const auto theme = has(L"--light") ? Aurelia::ThemePreset::ModernLight :
            has(L"--dark") ? Aurelia::ThemePreset::ModernDark :
            has(L"--minimal") ? Aurelia::ThemePreset::Minimal :
            has(L"--glass") ? Aurelia::ThemePreset::Glass : Aurelia::ThemePreset::ModernLight;
        demo.configureShowcase(capturePage,theme,uiScale,has(L"--workbench"),blurEnabled);
        const int auditControl = captureMode ? static_cast<int>(number(L"--audit-control=",0)) : 0;
        if (auditControl) demo.captureControls(auditControl);
        if (has(L"--autofit")) demo.requestAutoFit();
        bool previousBlur = blurEnabled;
        bool running = true;
        int smokeFrames = 0;
        int captureFrame = 0;
        const bool mainFirst = !has(L"--ab-secondary-first");
        const bool waitFirst = !has(L"--ab-pump-first");
        const bool fixedDpi = has(L"--dpi=");
        const bool noVsync = has(L"--vsync-off");
        const bool requireViewports = has(L"--require-viewports");
        const auto timingFrames = (std::max)(0L,number(L"--timing-frames=",0));
        const bool probeTarget = timingFrames && has(L"--ab-target-probe");
        std::ofstream timing;
        LARGE_INTEGER frequency{};
        QueryPerformanceFrequency(&frequency);
        if (timingFrames) {
            timing.open("aurelia-timing.csv");
            if (timing) timing << "frame,cpu_to_present_ms,submit_interval_ms,present_ms,input_dispatch_to_present_ms,input_message_to_present_ms,modal,blur,vsync,vertices,indices,viewports,result,"
                "wait_ms,resize_ms,setup_ms,ui_ms,main_draw_ms,platform_update_ms,platform_draw_ms,"
                "secondary_present_ms,dispatch_to_sample_ms,sample_to_present_ms,frame_cpu_ms,waitable,swap_flags,"
                "replay_mouse,exposure,main_presented,secondary_presents,"
                "message_to_dispatch_ms,handle_wait_ms,message_wake_wait_ms,"
                "gpu_query_collection_ms,occlusion_test_ms,occlusion_test_result,"
                "main_present_qpc,render_thread_cycles\n";
            else { smokeExitCode = 13; running = false; }
        }
        recordInput = timing.is_open();
        replayEnabled = recordInput && has(L"--audit-slider-input") && has(L"--workbench");
        if (replayEnabled) demo.captureControls(6);
        telemetryFrequency = frequency.QuadPart;
        std::optional<GpuTiming> gpuTiming;
        if (recordInput) {
            gpuTiming.emplace();
            if (!gpuTiming->open()) gpuTiming.reset();
        }
        LONGLONG lastPresent = 0, waitTicks = 0, messageWaitTicks = 0;
        bool framePermit = false;
        const auto tick = [] { return recordInput ? qpc() : 0; };
        long samples = 0;
        bool inFrame = false;
        bool occluded = false;
        bool backdropReady = false;
        ULONGLONG retryResize = 0;
        const auto milliseconds = [&](LONGLONG ticks) { return double(ticks)*1000.0/frequency.QuadPart; };
        const auto fail = [&](int code, const char* message) {
            OutputDebugStringA(message);
            if (smokeMode || recordInput) std::fprintf(stderr,"%s\n",message);
            smokeExitCode = code;
            running = false;
        };
        const auto hasVisibleSecondary = [&] {
#ifdef IMGUI_HAS_VIEWPORT
            if (ui.workspaceFeatures().multiViewport) {
                const auto& viewports = ImGui::GetPlatformIO().Viewports;
                for (int i=1; i<viewports.Size; ++i) {
                    const auto window = static_cast<HWND>(viewports[i]->PlatformHandle);
                    if (window && IsWindowVisible(window) && !IsIconic(window)) return true;
                }
            }
#endif
            return false;
        };
        const auto mainPaused = [&] {
            return (mainHidden && !captureMode && !smokeMode) || IsIconic(hwnd);
        };
        ImVec2 lastMainDisplay{};
        const auto renderFrame = [&](bool fromModalLoop) {
            if (!running || inFrame) return;
            bool secondaryOnly = mainPaused();
            if (secondaryOnly && !hasVisibleSecondary()) return;
            if (fromModalLoop && frameReady && !secondaryOnly && !occluded &&
                !std::exchange(framePermit,false) &&
                WaitForSingleObject(frameReady,0) != WAIT_OBJECT_0) return;
            struct FrameGuard {
                bool& flag;
                explicit FrameGuard(bool& value) : flag(value) { flag = true; }
                ~FrameGuard() { flag = false; }
            } guard(inFrame);
            const auto start = tick();
            const auto frameWait = std::exchange(waitTicks,0);
            const auto messageWait = std::exchange(messageWaitTicks,0);
            ULONG64 cyclesBefore = 0, cyclesAfter = 0;
            const bool haveCycles = recordInput && QueryThreadCycleTime(GetCurrentThread(),&cyclesBefore);
            LONGLONG resizeTicks = 0, setupTicks = 0, uiTicks = 0, mainDrawTicks = 0;
            LONGLONG platformUpdateTicks = 0, platformDrawTicks = 0, secondaryPresentTicks = 0;
            LONGLONG inputSample = 0, collectTicks = 0, testTicks = 0;
            std::optional<HRESULT> occlusionStatus;
            if (gpuTiming) {
                const auto collectStart = tick();
                gpuTiming->collect();
                collectTicks = tick()-collectStart;
            }
            if (occluded && !secondaryOnly) {
                const auto testStart = tick();
                const auto test = swapChain->Present(0,DXGI_PRESENT_TEST);
                if (recordInput) {
                    testTicks = tick()-testStart;
                    occlusionStatus = test;
                }
                if (FAILED(test)) { fail(3,"Aurelia: Present test failed"); return; }
                occluded = secondaryOnly = test == DXGI_STATUS_OCCLUDED;
                if (secondaryOnly && !hasVisibleSecondary()) return;
            }
            if (pendingWidth == renderSize.width && pendingHeight == renderSize.height)
                pendingWidth = pendingHeight = 0;
            if (!secondaryOnly && pendingWidth && pendingHeight && GetTickCount64() >= retryResize) {
                const auto resizeStart = tick();
                deviceContext->OMSetRenderTargets(0, nullptr, nullptr);
                releaseRenderTarget();
                const UINT width = pendingWidth, height = pendingHeight;
                const HRESULT resized = swapChain->ResizeBuffers(
                    0, width, height, DXGI_FORMAT_UNKNOWN, swapFlags);
                if (SUCCEEDED(resized)) {
                    retryResize = 0;
                    if (pendingWidth == width && pendingHeight == height) pendingWidth = pendingHeight = 0;
                } else {
                    if (FAILED(device->GetDeviceRemovedReason())) {
                        fail(11,"Aurelia: device lost during resize");
                        return;
                    }
                    OutputDebugStringA("Aurelia: resize failed; keeping the old target and retrying");
                    retryResize = GetTickCount64()+120;
                }
                if (!mainRtv) createRenderTarget();
                resizeTicks = tick()-resizeStart;
            }
            if (!secondaryOnly && !mainRtv && !createRenderTarget()) {
                fail(11,"Aurelia: render target could not be created");
                return;
            }
            const float effectiveScale = fixedDpi ? uiScale : windowScale;
            demo.setScale(effectiveScale);
            demo.updateWorkspace(ui);
            if (demo.wantsSvg() && !svgGallery) {
                ui.svg().setTextureBackend(Aurelia::Extensions::SVG::D3D11::textureBackend(device));
                svgGallery.emplace(ui);
            }
            const bool renderSvg = svgGallery && demo.wantsSvg();
            if (renderSvg && ui.scale() != effectiveScale) {
                ui.setScale(effectiveScale);
                ImGui::GetStyle().FontScaleDpi=effectiveScale;
            }

            if (demo.blurEnabled() != previousBlur) {
                previousBlur = demo.blurEnabled();
                if (previousBlur) {
                    shadersReady = blurResources.initialize(device,
                        Aurelia::Renderer::D3D11::executableShaderPath(),effectError);
                    if (!shadersReady) OutputDebugStringA(effectError.c_str());
                } else {
                    shadersReady = false;
                    blurResources.release();
                    scene.reset();
                    backdropReady = false;
                }
            }

            const float clearColor[] = {0.045f, 0.060f, 0.087f, 1.0f};
            if (shadersReady && !backdropReady) {
                if (gpuTiming) gpuTiming->begin(samples,GpuPass::Effects);
                backdropReady = scene.resize(device,DemoBackdrop::rasterSize,effectError) &&
                    blurResources.execute(deviceContext,scene.source(),DemoBackdrop::rasterSize,3.0f,2,effectError);
                if (gpuTiming) gpuTiming->end();
                if (!backdropReady) OutputDebugStringA(effectError.c_str());
            }
            if (smokeMode && blurEnabled && !backdropReady) {
                fail(7,"Aurelia: background and blur failed");
                return;
            }

            int vertices = 0, indices = 0;
            InputStamp submittedInput{};
            std::optional<ImU32> replayEventId;
            int viewportCount = 1, secondaryPresents = 0;
            const ImTextureID blurred = backdropReady
                ? static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(blurResources.output())) : 0;
            const auto uiStart = tick();
            setupTicks = uiStart-start-resizeTicks-collectTicks-testTicks;
            ui.renderFrame([&] {
                ImGui_ImplDX11_NewFrame();
                ImGui_ImplWin32_NewFrame();
                auto& display = ImGui::GetIO().DisplaySize;
                // Preserve the dockspace geometry while the host surface is paused.
                if (secondaryOnly) display = lastMainDisplay;
                else if (display.x > 0 && display.y > 0) lastMainDisplay = display;
                if (replayEnabled && replayCount) {
                    const auto track = demo.exposureTrack();
                    auto& input = *ImGui::GetCurrentContext();
                    auto& io = ImGui::GetIO();
                    // Attribute only a single drag move with no earlier event waiting.
                    const bool unambiguous = replayCount == 1 && replayEvents[0].action == 0 &&
                                             input.InputEventsQueue.empty();
                    io.AddFocusEvent(true);
                    for (std::size_t i=0; i<replayCount && track.width() > 0; ++i) {
                        const auto& event = replayEvents[i];
                        const int queued = input.InputEventsQueue.Size;
                        io.AddMousePosEvent(track.min.x + track.width()*event.fraction,
                                            (track.min.y+track.max.y)*0.5f);
                        if (unambiguous && input.InputEventsQueue.Size > queued)
                            replayEventId = input.InputEventsQueue.back().EventId;
                        if (event.action) io.AddMouseButtonEvent(0,event.action == 1);
                    }
                    replayCount = 0;
                }
                if (recordInput) {
                    inputSample = qpc();
                    const auto input = std::exchange(newestInput,InputStamp{});
                    if (!replayEnabled) submittedInput = input;
                }
                if (!captureMode) return;
                auto& io = ImGui::GetIO();
                io.DeltaTime = 1.0f/60;
                auto action = scrollCapture ? demo.pageCenter() : demo.actionCenter();
                if (renderSvg) action = svgGallery->actionCenter();
                io.AddMousePosEvent((hover || scrollCapture) && action.x > 0 ? action.x : -FLT_MAX,
                                    (hover || scrollCapture) && action.y > 0 ? action.y : -FLT_MAX);
                const int scrollFrame = auditControl == 5 ? 18 : 8;
                if (scrollCapture && captureFrame == scrollFrame) io.AddMouseWheelEvent(0,-14.0f);
                if (has(L"--animate") && captureFrame == 8) demo.setAnimationTarget();
                if (has(L"--focus") && captureFrame == 5) demo.requestActionFocus();
                if ((auditControl == 1 || auditControl == 4 || auditControl == 5) && captureFrame >= 8 && captureFrame <= 10) {
                    const auto field = demo.controlCenter();
                    io.AddMousePosEvent(field.x,field.y);
                    if (captureFrame == 9) io.AddMouseButtonEvent(0,true);
                    if (captureFrame == 10) io.AddMouseButtonEvent(0,false);
                }
                if (auditControl == 1 && captureFrame >= 18 &&
                    (has(L"--audit-row-hover") || has(L"--audit-row-press"))) {
                    const auto field = demo.controlCenter();
                    io.AddMousePosEvent(field.x,field.y+66*uiScale);
                    if (has(L"--audit-row-press") && captureFrame == captureAt-2)
                        io.AddMouseButtonEvent(0,true);
                }
                if (auditControl == 1 && has(L"--audit-nav") &&
                    (captureFrame == 18 || captureFrame == 19))
                    io.AddKeyEvent(ImGuiKey_DownArrow,captureFrame==18);
                if (auditControl == 6 && captureFrame >= 8 && captureFrame <= 16) {
                    const auto track = demo.exposureTrack();
                    const bool outside = captureFrame >= 11;
                    io.AddMousePosEvent(track.min.x+track.width()*(outside ? .92f : .22f),
                        (track.min.y+track.max.y)*.5f+(outside ? 24*effectiveScale : 0));
                    if (captureFrame == 9) io.AddMouseButtonEvent(0,true);
                    if (captureFrame == 16) io.AddMouseButtonEvent(0,false);
                }
                if (pressed && captureFrame == captureAt-2)
                    io.AddMouseButtonEvent(0,true);
                if (captureFrame == 3 && (has(L"--popup") || has(L"--modal")))
                    demo.openCaptureOverlay(has(L"--modal"));
            }, [&](Aurelia::AureliaContext& frame) {
                if (replayEventId) {
                    const auto& consumed = ImGui::GetCurrentContext()->InputEventsTrail;
                    if (std::any_of(consumed.begin(),consumed.end(),[&](const ImGuiInputEvent& event) {
                        return event.EventId == *replayEventId;
                    })) submittedInput = replayEvents[0].stamp;
                }
                if (backdropReady && !secondaryOnly) {
                    const auto* viewport = ImGui::GetMainViewport();
                    const ImVec2 origin = viewport->Pos;
                    ImGui::GetBackgroundDrawList()->AddImage(
                        static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(scene.source())),
                        origin,{origin.x+viewport->Size.x,origin.y+viewport->Size.y});
                }
                if (renderSvg) {
                    if (svgGallery->draw(frame)) demo.requestSvg(false);
                } else {
                    demo.draw(frame,blurred);
                }
                if (requireViewports && frame.workspaceFeatures().multiViewport) {
                    const float right = ImGui::GetMainViewport()->WorkSize.x;
                    frame.appWindow("Secondary viewport smoke",
                        {.position=ImVec2{right+36,48},.size={238,145},.dockable=false},[&] {
                            frame.text("D3D11 platform window");
                        });
                }
                if (pipelineHud) {
                    const auto info = frame.frameInfo();
                    char label[64];
                    std::snprintf(label,sizeof(label),"Frame %d  |  %.1f FPS",info.frameIndex,info.fps);
                    frame.background().line({0,0},{info.displaySize.x,0},IM_COL32(80,155,255,255),2);
                    const float y = info.displaySize.y-28;
                    frame.foreground().filledRect({{12,y},{205,y+23}},IM_COL32(16,29,48,235),4);
                    frame.foreground().text({18,y+3},label,IM_COL32_WHITE);
                }
            }, [&](ImDrawData& data) {
                const auto drawStart = tick();
                uiTicks = drawStart-uiStart;
                if (!data.Valid || secondaryOnly) return;
                vertices = data.TotalVtxCount;
                indices = data.TotalIdxCount;
                const bool clear = !backdropReady || data.DisplaySize.x*data.FramebufferScale.x != renderSize.width ||
                    data.DisplaySize.y*data.FramebufferScale.y != renderSize.height;
                if (clear || probeTarget) {
                    if (gpuTiming) gpuTiming->begin(samples,GpuPass::Acquire);
                    deviceContext->ClearRenderTargetView(mainRtv,clearColor);
                    if (gpuTiming) gpuTiming->end();
                }
                if (gpuTiming) gpuTiming->begin(samples,GpuPass::Main);
                deviceContext->OMSetRenderTargets(1, &mainRtv, nullptr);
                ImGui_ImplDX11_RenderDrawData(&data);
                if (gpuTiming) gpuTiming->end();
                mainDrawTicks = tick()-drawStart;
            });
            const auto presentSecondary = [&] {
#ifdef IMGUI_HAS_VIEWPORT
                if (viewportCount < 2) return;
                const auto startPresent = tick();
                auto& platform = ImGui::GetPlatformIO();
                for (int i=1; i<platform.Viewports.Size; ++i) {
                    auto* viewport = platform.Viewports[i];
                    if (viewport->Flags & ImGuiViewportFlags_IsMinimized) continue;
                    if (platform.Platform_SwapBuffers) platform.Platform_SwapBuffers(viewport,nullptr);
                    if (platform.Renderer_SwapBuffers) {
                        platform.Renderer_SwapBuffers(viewport,nullptr);
                        ++secondaryPresents;
                    }
                }
                secondaryPresentTicks = tick()-startPresent;
#endif
            };
#ifdef IMGUI_HAS_VIEWPORT
            if (ui.workspaceFeatures().multiViewport) {
                const auto updateStart = tick();
                ImGui::UpdatePlatformWindows();
                const auto drawStart = tick();
                platformUpdateTicks = drawStart-updateStart;
                auto& platform = ImGui::GetPlatformIO();
                const auto& viewports = platform.Viewports;
                viewportCount = viewports.Size;
                if (viewportCount > 1) {
                    if (gpuTiming) gpuTiming->begin(samples,GpuPass::Secondary);
                    for (int i=1; i<viewports.Size; ++i) {
                        auto* viewport = viewports[i];
                        if (viewport->Flags & ImGuiViewportFlags_IsMinimized) continue;
                        if (platform.Platform_RenderWindow) platform.Platform_RenderWindow(viewport,nullptr);
                        if (platform.Renderer_RenderWindow) platform.Renderer_RenderWindow(viewport,nullptr);
                    }
                    if (gpuTiming) gpuTiming->end();
                }
                platformDrawTicks = tick()-drawStart;
                if (smokeMode || recordInput) {
                    for (int i=1; i<viewports.Size; ++i) {
                        const auto* data = viewports[i]->DrawData;
                        if (data && data->Valid) {
                            vertices += data->TotalVtxCount;
                            indices += data->TotalIdxCount;
                        }
                    }
                }
            }
#endif
            // Present the main window before a secondary swap chain can block its submission.
            if (!mainFirst || captureMode) presentSecondary();
            if (renderSvg) ui.svg().finishFrame();
            if (smokeMode && smokeFrames >= 2 && (vertices <= 0 ||
                (requireViewports && viewportCount < 2))) {
                fail(2,"Aurelia: expected populated main or secondary draw data");
                return;
            }
            if (smokeExitCode) { running = false; return; }
            if (captureMode && ++captureFrame >= captureAt) {
                if (!saveCapture()) smokeExitCode = 10;
                running = false;
                return;
            }
            const UINT interval = !smokeMode && !captureMode && !modalSizing &&
                                  !noVsync && demo.vsyncEnabled() ? 1 : 0;
            const UINT flags = !interval && tearingSupported ? DXGI_PRESENT_ALLOW_TEARING : 0;
            const auto before = recordInput ? qpc() : 0;
            const HRESULT result = secondaryOnly ? S_OK : swapChain->Present(interval,flags);
            const auto after = tick();
            if (mainFirst && SUCCEEDED(result)) presentSecondary();
            if (recordInput) {
                const bool measuredCycles = haveCycles && QueryThreadCycleTime(GetCurrentThread(),&cyclesAfter);
                timing << samples << ',' << milliseconds(before-start) << ','
                       << (lastPresent ? milliseconds(before-lastPresent) : 0) << ','
                       << milliseconds(after-before) << ',';
                if (!secondaryOnly && submittedInput.dispatched) timing << milliseconds(before-submittedInput.dispatched);
                timing << ',';
                if (!secondaryOnly && submittedInput.posted) timing << milliseconds(before-submittedInput.posted);
                timing << ',' << modalSizing << ',' << backdropReady << ',' << interval << ','
                       << vertices << ',' << indices << ',' << viewportCount << ',' << result << ','
                       << milliseconds(frameWait) << ',' << milliseconds(resizeTicks) << ','
                       << milliseconds(setupTicks) << ',' << milliseconds(uiTicks) << ','
                       << milliseconds(mainDrawTicks) << ',' << milliseconds(platformUpdateTicks) << ','
                       << milliseconds(platformDrawTicks) << ',' << milliseconds(secondaryPresentTicks) << ',';
                if (!secondaryOnly && submittedInput.dispatched) timing << milliseconds(inputSample-submittedInput.dispatched);
                timing << ',';
                if (!secondaryOnly && submittedInput.dispatched) timing << milliseconds(before-inputSample);
                timing << ',' << milliseconds(setupTicks+uiTicks+mainDrawTicks+platformUpdateTicks+platformDrawTicks)
                       << ',' << (frameReady != nullptr) << ',' << swapFlags
                       << ',' << submittedInput.replay << ',' << demo.previewExposure()
                       << ',' << !secondaryOnly << ',' << secondaryPresents << ',';
                if (!secondaryOnly && submittedInput.posted)
                    timing << milliseconds(submittedInput.dispatched-submittedInput.posted);
                timing << ',' << milliseconds(frameWait-messageWait) << ',' << milliseconds(messageWait)
                       << ',' << milliseconds(collectTicks) << ',';
                if (occlusionStatus) timing << milliseconds(testTicks);
                timing << ',';
                if (occlusionStatus) timing << *occlusionStatus;
                timing << ',';
                if (!secondaryOnly) timing << before;
                timing << ',';
                if (measuredCycles && cyclesAfter >= cyclesBefore) timing << cyclesAfter-cyclesBefore;
                timing << '\n';
                lastPresent = before;
                if (++samples >= timingFrames) running = false;
            }
            if (FAILED(result)) {
                if (FAILED(device->GetDeviceRemovedReason()))
                    fail(11,"Aurelia: D3D11 device lost during Present");
                else
                    fail(3,"Aurelia: Present failed");
                return;
            }
            if (smokeMode && ++smokeFrames >= 3) running = false;
            if (!secondaryOnly && !smokeMode && !captureMode && result == DXGI_STATUS_OCCLUDED)
                occluded = true;
        };
        const std::function<void(bool)> renderOnce = [&](bool fromModalLoop) {
            try {
                renderFrame(fromModalLoop);
            } catch (const std::exception& error) {
                fail(14,error.what());
            }
        };
        redraw = &renderOnce;
        const auto pumpMessages = [&] {
            MSG msg{};
            while (running && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) { running = false; break; }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        };
        ULONGLONG nextPausedFrame = 0;
        while (running) {
            const bool pacing = frameReady && !smokeMode && !captureMode && !mainPaused() && !occluded;
            if (!waitFirst || !pacing) pumpMessages();
            if (!running) break;
            if (mainPaused() || occluded) {
                const auto now = GetTickCount64();
                if (now < nextPausedFrame) {
                    const auto timeout = static_cast<DWORD>(nextPausedFrame-now);
                    MsgWaitForMultipleObjectsEx(0,nullptr,timeout,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                    continue;
                }
                nextPausedFrame = now + (hasVisibleSecondary() ? 16 : 50);
            } else if (frameReady && !smokeMode && !captureMode) {
                const auto waitStart = tick();
                const auto ready = MsgWaitForMultipleObjectsEx(1,&frameReady,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                const auto waited = tick()-waitStart;
                waitTicks += waited;
                if (ready == WAIT_OBJECT_0+1) {
                    messageWaitTicks += waited;
                    if (waitFirst && pacing) pumpMessages();
                    continue;
                }
                if (ready != WAIT_OBJECT_0) { fail(12,"Aurelia: frame wait failed"); break; }
                if (waitFirst) {
                    // Both the frame handle and new input can be ready. Read that
                    // input before NewFrame and let a nested modal loop use this permit.
                    framePermit = true;
                    pumpMessages();
                    if (!running) break;
                    if (!std::exchange(framePermit,false)) continue;
                }
            }
            renderOnce(false);
        }
        redraw = nullptr;
        if (gpuTiming) gpuTiming->collect();
        replayEnabled = false;
        recordInput = false;
    }
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ui.shutdown();
    deviceContext->ClearState();
    deviceContext->Flush();
    blurResources.release();
    scene.reset();
    cleanupDevice();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, instance);
    return smokeExitCode;
}
