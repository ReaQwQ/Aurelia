#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <aurelia.hpp>
#include <cstdio>
#include <Aurelia/Renderer/D3D11/effect_backend.hpp>
#include "demo_ui.hpp"
#include "backdrop.hpp"
#ifdef AURELIA_EXAMPLE_SVG
#include "svg_gallery.hpp"
#include <Aurelia/Extensions/SVG/D3D11/texture.hpp>
#include <optional>
#endif
#include <algorithm>
#include <array>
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

void releaseRenderTarget() {
    if (mainRtv) { mainRtv->Release(); mainRtv = nullptr; }
}

bool createRenderTarget() {
    ID3D11Texture2D* backBuffer = nullptr;
    if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)))) return false;
    const HRESULT result = device->CreateRenderTargetView(backBuffer, nullptr, &mainRtv);
    backBuffer->Release();
    return SUCCEEDED(result);
}

void cleanupDevice() {
    releaseRenderTarget();
    if (swapChain) { swapChain->Release(); swapChain = nullptr; }
    if (deviceContext) { deviceContext->Release(); deviceContext = nullptr; }
    if (device) { device->Release(); device = nullptr; }
}

bool createDevice(HWND hwnd, bool warp) {
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = hwnd;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL createdLevel{};
    const HRESULT result = D3D11CreateDeviceAndSwapChain(
        nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2,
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
bool blurReadbackSmoke(aurelia::effects::d3d11::BlurResources& blur,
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
    const auto weights = aurelia::effects::gaussianWeights(3.0f);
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
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam))
        return true;
    switch (msg) {
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
        info->ptMinTrackSize = {760, 480};
        return 0;
    }
    case WM_SIZE:
        if (wparam != SIZE_MINIMIZED && swapChain) {
            pendingWidth = LOWORD(lparam);
            pendingHeight = HIWORD(lparam);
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
    const int capturePage = has(L"--workspace") ? 11 :
        static_cast<int>((std::clamp)(number(L"--page=",0),0L,11L));
    const float uiScale = static_cast<float>((std::clamp)(number(L"--dpi=",100),80L,200L))/100.0f;
    const bool compact = has(L"--compact");
    int windowWidth = compact ? 860 : 1150;
    int windowHeight = compact ? 620 : 740;
#ifdef AURELIA_EXAMPLE_SVG
    const bool showSvg = has(L"--svg-gallery");
    if (showSvg && captureMode && !compact) {
        windowWidth = (std::max)(windowWidth, static_cast<int>(1120 * uiScale));
        windowHeight = (std::max)(windowHeight, static_cast<int>(620 * uiScale));
    }
#endif
    const bool hover = has(L"--hover") || has(L"--pressed");
    const bool pressed = has(L"--pressed");
    const bool scrollCapture = has(L"--scroll");
    const bool smokeMode = commandLine && std::wcsstr(commandLine, L"--smoke") != nullptr;
    const bool blurEnabled = !commandLine || !std::wcsstr(commandLine,L"--no-blur");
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
    if (!createDevice(hwnd, has(L"--warp"))) {
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, instance);
        return 1;
    }
    // Draw the scene before ImGui so it can serve as the blurred backdrop.
    aurelia::effects::d3d11::BlurResources blurResources;
    DemoBackdrop scene;
    std::string effectError;
    bool shadersReady = blurEnabled && blurResources.initialize(
        device, aurelia::effects::d3d11::executableShaderPath(), effectError);
    if (blurEnabled && !shadersReady) OutputDebugStringA(effectError.c_str());
    if (smokeMode && blurEnabled) {
        std::string error;
        const auto plan = aurelia::effects::makeBlurPlan(
            {800, 600}, {aurelia::effects::BlurSource::Backdrop, {0, 0, 800, 600}});
        if (!shadersReady ||
            !blurResources.resize(plan.scratchSize, error) ||
            !blurResources.updateConstants(deviceContext, plan.scratchSize,
                aurelia::effects::d3d11::Axis::Horizontal, 3.0f, error) ||
            !blurResources.updateConstants(deviceContext, plan.scratchSize,
                aurelia::effects::d3d11::Axis::Vertical, 3.0f, error) ||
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
        UpdateWindow(hwnd);
    }

    IMGUI_CHECKVERSION();
    aurelia::AureliaContext ui;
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
    if (ImFont* body = ui.fonts().get(aurelia::FontRole::Body)) {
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
        aurelia::Theme demoTheme = ui.theme();
        demoTheme.colors.panel = IM_COL32(21, 25, 40, 225);
        ui.setTheme(demoTheme);
        DemoUI demo;
#ifdef AURELIA_EXAMPLE_SVG
        std::optional<SvgGallery> svgGallery;
        if (showSvg) {
            ui.setScale(uiScale);
            ui.svg().setTextureBackend(svgTextureBackend(device));
            svgGallery.emplace(ui);
        }
#endif
        const auto theme = has(L"--light") ? aurelia::ThemePreset::ModernLight :
            has(L"--minimal") ? aurelia::ThemePreset::Minimal :
            has(L"--glass") ? aurelia::ThemePreset::Glass : aurelia::ThemePreset::ModernDark;
        demo.configureShowcase(capturePage,theme,uiScale,has(L"--workbench"),blurEnabled);
        const int auditControl = captureMode ? static_cast<int>(number(L"--audit-control=",0)) : 0;
        if (auditControl) demo.captureControls(auditControl);
        if (has(L"--autofit")) demo.requestAutoFit();
        bool previousBlur = blurEnabled;
        bool running = true;
        int smokeFrames = 0;
        int captureFrame = 0;
        while (running) {
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
                if (msg.message == WM_QUIT) running = false;
            }
            if (!running) break;
            if (IsIconic(hwnd)) { Sleep(10); continue; }
            if (pendingWidth != 0 && pendingHeight != 0) {
                deviceContext->OMSetRenderTargets(0, nullptr, nullptr);
                ID3D11ShaderResourceView* empty = nullptr;
                deviceContext->PSSetShaderResources(0, 1, &empty);
                releaseRenderTarget();
                const HRESULT resized = swapChain->ResizeBuffers(
                    0, pendingWidth, pendingHeight, DXGI_FORMAT_UNKNOWN, 0);
                pendingWidth = pendingHeight = 0;
                if (SUCCEEDED(resized)) createRenderTarget();
            }
            if (!mainRtv) createRenderTarget();
            if (!mainRtv) { Sleep(10); continue; }
            demo.updateWorkspace(ui);

            if (demo.blurEnabled() != previousBlur) {
                previousBlur = demo.blurEnabled();
                if (previousBlur) {
                    shadersReady = blurResources.initialize(device,
                        aurelia::effects::d3d11::executableShaderPath(),effectError);
                    if (!shadersReady) OutputDebugStringA(effectError.c_str());
                } else {
                    shadersReady = false;
                    blurResources.release();
                    scene.reset();
                }
            }

            // Capture the scene before drawing any ImGui windows.
            ID3D11Texture2D* frameBuffer = nullptr;
            if (shadersReady && FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&frameBuffer)))) {
                if (smokeMode) { smokeExitCode = 6; break; }
                Sleep(10); continue;
            }
            D3D11_TEXTURE2D_DESC frameDesc{};
            if (frameBuffer) frameBuffer->GetDesc(&frameDesc);
            const aurelia::effects::Extent screenSize{frameDesc.Width,frameDesc.Height};
            const float clearColor[] = {0.045f, 0.060f, 0.087f, 1.0f};
            deviceContext->OMSetRenderTargets(1, &mainRtv, nullptr);
            deviceContext->ClearRenderTargetView(mainRtv, clearColor);
            bool blurSuccessful = false;
            if (shadersReady) {
                blurSuccessful = scene.resize(device, screenSize, effectError) &&
                    blurResources.drawScene(deviceContext, scene.source(), mainRtv,
                                            screenSize, effectError) &&
                    blurResources.captureAndBlur(deviceContext, frameBuffer, screenSize,
                                                 3.0f, 2, effectError);
                if (!blurSuccessful) OutputDebugStringA(effectError.c_str());
            }
            if (frameBuffer) frameBuffer->Release();
            if (smokeMode && blurEnabled && !blurSuccessful) { smokeExitCode = 7; break; }

            const ImTextureID blurred = blurSuccessful
                ? static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(blurResources.output())) : 0;
            ui.renderFrame([&] {
                ImGui_ImplDX11_NewFrame();
                ImGui_ImplWin32_NewFrame();
                if (!captureMode) return;
                auto& io = ImGui::GetIO();
                io.DeltaTime = 1.0f/60;
                auto action = scrollCapture ? demo.pageCenter() : demo.actionCenter();
#ifdef AURELIA_EXAMPLE_SVG
                if (svgGallery) action = svgGallery->actionCenter();
#endif
                io.AddMousePosEvent((hover || scrollCapture) && action.x > 0 ? action.x : -FLT_MAX,
                                    (hover || scrollCapture) && action.y > 0 ? action.y : -FLT_MAX);
                if (scrollCapture && captureFrame == 8) io.AddMouseWheelEvent(0,-14.0f);
                if (has(L"--animate") && captureFrame == 8) demo.setAnimationTarget();
                if (has(L"--focus") && captureFrame == 5) demo.requestActionFocus();
                if ((auditControl == 1 || auditControl == 4) && captureFrame >= 8 && captureFrame <= 10) {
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
                if (pressed && captureFrame == captureAt-2)
                    io.AddMouseButtonEvent(0,true);
                if (captureFrame == 3 && (has(L"--popup") || has(L"--modal")))
                    demo.openCaptureOverlay(has(L"--modal"));
            }, [&](aurelia::AureliaContext& frame) {
#ifdef AURELIA_EXAMPLE_SVG
                if (svgGallery) svgGallery->draw(frame);
                else
#endif
                    demo.draw(frame,blurred);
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
                if (smokeMode && (!data.Valid || data.TotalVtxCount <= 0)) {
                    smokeExitCode = 2;
                    return;
                }
                deviceContext->OMSetRenderTargets(1, &mainRtv, nullptr);
                ImGui_ImplDX11_RenderDrawData(&data);
            });
#ifdef IMGUI_HAS_VIEWPORT
            if (ui.workspaceFeatures().multiViewport) {
                ImGui::UpdatePlatformWindows();
                ImGui::RenderPlatformWindowsDefault();
            }
#endif
#ifdef AURELIA_EXAMPLE_SVG
            if (svgGallery) ui.svg().finishFrame();
#endif
            if (smokeExitCode) break;
            if (captureMode && ++captureFrame >= captureAt) {
                if (!saveCapture()) smokeExitCode = 10;
                break;
            }
            const HRESULT presentResult = swapChain->Present((smokeMode || captureMode) ? 0 : (demo.vsyncEnabled() ? 1 : 0), 0);
            if (smokeMode) {
                if (FAILED(presentResult)) { smokeExitCode = 3; break; }
                if (++smokeFrames >= 3) break;
            }
        }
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
