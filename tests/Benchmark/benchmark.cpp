#include <aurelia.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <numeric>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <malloc.h>
#endif
#ifdef AURELIA_BENCH_D3D11
#include <Aurelia/Renderer/D3D11/effect_backend.hpp>
#endif
#ifdef AURELIA_BENCH_SVG
#include <lunasvg.h>
#ifdef AURELIA_BENCH_D3D11
#include <Aurelia/Extensions/SVG/D3D11/texture.hpp>
#include <dxgi1_4.h>
#endif
#endif

namespace {
using Clock = std::chrono::steady_clock;
std::size_t allocations, allocatedBytes;
std::FILE* rawSamples;
void record([[maybe_unused]] std::size_t size) {
#ifdef AURELIA_BENCH_ALLOCATIONS
    ++allocations;
    allocatedBytes += size;
#endif
}

struct Measurement {
    std::vector<double> samples;
    std::size_t count = 0, bytes = 0;

    void add(Clock::time_point start, std::size_t alloc, std::size_t memory) {
        samples.push_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count());
        count += allocations - alloc;
        bytes += allocatedBytes - memory;
    }
    void print(const char* name, int batch = 1, int warmup = 60) {
        if (rawSamples) for (std::size_t i=0; i<samples.size(); ++i)
            std::fprintf(rawSamples,"%s,%zu,%.6f,%d\n",name,i,samples[i]/batch,batch);
        std::sort(samples.begin(), samples.end());
        const auto n = samples.size();
        const double total = std::accumulate(samples.begin(),samples.end(),0.0);
        const double mean = total/n;
        double squared = 0;
        for (const double sample : samples) squared += (sample-mean)*(sample-mean);
        const auto percentile = [&](double q) { return samples[static_cast<std::size_t>((n-1)*q)]/batch; };
        std::printf("%s,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%zu,%d,%d,%.3f,%.6f,%.3f,%.3f,%.3f\n",
            name,mean/batch,percentile(.5),percentile(.95),percentile(.99),
            double(count)/n/batch,double(bytes)/n/batch,n,batch,warmup,std::sqrt(squared/n)/batch,total/1e6,
            percentile(.9),samples.front()/batch,samples.back()/batch);
    }
};

template<class Work>
void measure(const char* name, int frames, Work work, int batch = 1, int warmup = 60) {
    Measurement m;
    m.samples.reserve(frames);
    for (int frame=-warmup; frame<frames; ++frame) {
        const auto count = allocations, bytes = allocatedBytes;
        const auto start = Clock::now();
        for (int i=0; i<batch; ++i) work(frame);
        if (frame >= 0) m.add(start,count,bytes);
    }
    m.print(name,batch,warmup);
}

void* imguiAlloc(std::size_t size, void*) { record(size); return std::malloc(size); }
void imguiFree(void* p, void*) { std::free(p); }

void printWorkingSet() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    if (GetProcessMemoryInfo(GetCurrentProcess(),&memory,sizeof(memory)))
        std::fprintf(stderr,"working_set_bytes=%zu peak_working_set_bytes=%zu\n",
                     std::size_t(memory.WorkingSetSize),std::size_t(memory.PeakWorkingSetSize));
#endif
}

void setIO() {
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1280,720};
    io.DeltaTime = 1.0f/60;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
}

void benchmarkRenderHotPath() {
    using namespace Aurelia;
    Context ui;
    ui.initialize();
    ImGui::SetCurrentContext(ui.imguiContext());
    setIO();
    auto& io = ImGui::GetIO();
    io.DisplaySize = {900,6400};
    const WindowOptions options{.bounds={{20,20},{880,6300}},.draggable=false};
    std::array<std::string,128> labels;
    std::array<std::string,128> values;
    for (std::size_t i=0; i<labels.size(); ++i) {
        labels[i] = "Property " + std::to_string(i);
        values[i] = "Example text";
    }
    for (const int capacity : {0,128,4096}) {
        int vertices = 0, indices = 0, commands = 0;
        const char* name = capacity == 0 ? "render_buttons_128" :
                           capacity == 128 ? "render_text_fields_128x128" : "render_text_fields_128x4096";
        const auto draw = [&](Context& frame) {
            frame.window("Render hot path",options,[&] {
                frame.panel("Property sheet",[&] {
                    for (std::size_t i=0; i<labels.size(); ++i) {
                        if (capacity == 0) frame.button(labels[i].c_str());
                        else frame.textInput(labels[i].c_str(),&values[i],
                            {.maxBytes=static_cast<std::size_t>(capacity)});
                    }
                });
            });
        };
        measure(name,1500,[&](int) { ui.renderFrame([] {},draw,[](ImDrawData&) {}); });
        ui.renderFrame([] {},draw,[&](const ImDrawData& data) {
            vertices = data.TotalVtxCount;
            indices = data.TotalIdxCount;
            for (const auto* list : data.CmdLists) commands += list->CmdBuffer.Size;
        });
        std::fprintf(stderr,"%s: commands=%d vertices=%d indices=%d\n",name,commands,vertices,indices);
    }
}

void benchmarkProductivity(bool inspector) {
    using namespace Aurelia;
    Context ui;
    ui.initialize();
    ImGui::SetCurrentContext(ui.imguiContext());
    setIO();
    if (inspector) {
        Extensions::Inspector::Capture capture;
        for (const bool enabled : {false,true}) {
            ui.setInspector(enabled ? &capture : nullptr);
            measure(enabled ? "inspector_enabled_100" : "inspector_disabled_100",1000,[&](int) {
                ui.renderFrame([]{},[&](Context& ui) {
                    ui.appWindow("Inspected", {.size={800,500}}, [&] {
                        for (std::uint64_t i=0; i<100; ++i) {
                            auto id = ui.id(i);
                            ui.button("Record");
                        }
                    });
                },[](const ImDrawData&) {});
            });
        }
        ui.setInspector(nullptr);
        return;
    }
    Layout::VirtualRows fixed(1'000'000,20), variable(1'000'000,20);
    for (int i=0; i<variable.size(); i+=100) variable.setExtent(i,28);
    for (const bool varied : {false,true}) {
        auto& rows = varied ? variable : fixed;
        unsigned submitted = 0;
        int vertices = 0, indices = 0;
        measure(varied ? "virtual_variable_1m" : "virtual_fixed_1m",1000,[&](int frame) {
            submitted=0;
            ui.renderFrame([]{},[&](Context& ui) {
                ui.appWindow("Records", {.size={540,420}}, [&] {
                    if (auto pane = ui.scrollArea("Rows"); pane) {
                        Layout::VirtualList(rows,{.overscan=3,.scrollToItem=
                            frame >= 0 && frame % 32 == 0 ? std::optional<int>(frame*999) : std::nullopt},[&](int i) {
                            ++submitted;
                            ImGui::Text("Record %07d",i+1);
                        });
                    }
                });
            },[&](const ImDrawData& data) { vertices=data.TotalVtxCount; indices=data.TotalIdxCount; });
        });
        std::fprintf(stderr,"variable=%d rows=%u vertices=%d indices=%d\n",varied,submitted,vertices,indices);
        if (!submitted || submitted > 100) throw std::runtime_error("Unexpected virtual submission count");
    }
}

void benchmarkWorkspace() {
    using namespace Aurelia;
    for (const bool docked : {false,true}) {
        if (docked && !Context::supportedWorkspaceFeatures().docking) continue;
        for (const int count : {1,4,16}) {
            if (docked && count != 4) continue;
            Context ui;
            ui.initialize();
            ui.setWorkspaceFeatures({docked,false});
            ImGui::SetCurrentContext(ui.imguiContext());
            setIO();
            std::array<std::array<char,32>,16> titles{};
            std::array<DockPlacement,4> placements{};
            constexpr std::array splits{
                DockSplit{0,DockDirection::Left,0.5f},DockSplit{1,DockDirection::Up,0.5f},
                DockSplit{2,DockDirection::Up,0.5f}
            };
            for (int i=0; i<count; ++i) {
                std::snprintf(titles[i].data(),titles[i].size(),"Panel %d",i+1);
                if (i < 4) placements[i] = {titles[i].data(),std::size_t(i+3)};
            }
            const auto windows = [&] {
                for (int i=0; i<count; ++i) {
                    const ImVec2 position{float(8+320*(i%4)),float(8+176*(i/4))};
                    ui.appWindow(titles[i].data(),{.position=position,.size={304,160}},[&] {
                        ui.button("Apply");
                        ui.scrollArea("Rows",[&] {
                            ImGuiListClipper clipper;
                            clipper.Begin(10000);
                            while (clipper.Step())
                                for (int line=clipper.DisplayStart; line<clipper.DisplayEnd; ++line)
                                    ImGui::Text("Asset %05d",line);
                        });
                    });
                }
            };
            const auto name = docked ? std::string("workspace_docked_4") :
                "workspace_floating_"+std::to_string(count);
            measure(name.c_str(),1200,[&](int) {
                ui.renderFrame([] {},[&](Context&) {
                    if (docked) ui.dockSpace("Workspace",{.splits=splits,.windows=placements},windows);
                    else windows();
                },[](ImDrawData&) {});
            },1,180);
            ui.shutdown();
        }
    }
}

volatile float result;

#ifdef AURELIA_BENCH_SVG
void benchmarkSvgClip() {
    using namespace Aurelia;
    Context ui;
    ui.initialize();
    ImGui::SetCurrentContext(ui.imguiContext());
    setIO();
    auto& cache = ui.svg();
    cache.setTextureBackend({nullptr, [](void*,SvgBitmap) noexcept { return ImTextureID(1); },
                             [](void*,ImTextureID) noexcept {}});
    auto icon = cache.load(R"(<svg viewBox="0 0 24 16"><rect width="24" height="16" fill="#25aa7f"/></svg>)");
    constexpr int count = 512;
    for (bool clipped : {false,true}) {
        const float y = clipped ? 1500.0f : 30.0f;
        const char* name = clipped ? "svg_clipped_512" : "svg_visible_512";
        measure(name,1500,[&](int) {
            ui.renderFrame([] {},[&](Context& frame) {
                auto layer = frame.foreground();
                for (int i=0; i<count; ++i) {
                    const float x = 20.0f+(i%53)*16;
                    layer.svg(icon,{{x,y},{x+24,y+24}});
                }
            },[&](const ImDrawData& data) {
                if (data.TotalVtxCount != (clipped ? 0 : count*4))
                    throw std::runtime_error("Unexpected clipped SVG geometry");
            });
            cache.finishFrame();
        });
    }
}

void benchmarkSvg([[maybe_unused]] bool warp) {
    using namespace Aurelia;
    struct Upload {
        SvgTextureBackend backend{};
        Measurement* measured = nullptr;
        ImTextureID next = 0;
    } upload;
#ifdef AURELIA_BENCH_D3D11
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    if (FAILED(D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE,
        nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, nullptr)))
        throw std::runtime_error("Could not create the SVG benchmark device");
    upload.backend = Aurelia::Extensions::SVG::D3D11::textureBackend(device.Get());
    std::fprintf(stderr,"svg_backend=%s\n",warp ? "d3d11_warp" : "d3d11_hardware");
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
    Microsoft::WRL::ComPtr<IDXGIAdapter> dxgiAdapter;
    Microsoft::WRL::ComPtr<IDXGIAdapter3> memoryAdapter;
    if (SUCCEEDED(device.As(&dxgiDevice)) && SUCCEEDED(dxgiDevice->GetAdapter(dxgiAdapter.GetAddressOf())))
        (void)dxgiAdapter.As(&memoryAdapter);
    const auto videoUsage = [&](int dpi) {
        DXGI_QUERY_VIDEO_MEMORY_INFO local{}, nonLocal{};
        if (memoryAdapter &&
            SUCCEEDED(memoryAdapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local)) &&
            SUCCEEDED(memoryAdapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &nonLocal)))
            std::fprintf(stderr,"svg_dxgi_usage,dpi=%d,local_bytes=%llu,non_local_bytes=%llu\n",
                dpi, static_cast<unsigned long long>(local.CurrentUsage),
                static_cast<unsigned long long>(nonLocal.CurrentUsage));
    };
    videoUsage(0);
#else
    std::fputs("svg_backend=synthetic\n",stderr);
#endif

    AureliaContext ui;
    ui.initialize();
    ImGui::SetCurrentContext(ui.imguiContext());
    setIO();
    auto& cache = ui.svg();
    const SvgTextureBackend callbacks{&upload,
        [](void* user, SvgBitmap bitmap) noexcept {
            auto& upload = *static_cast<Upload*>(user);
            const auto count = allocations, bytes = allocatedBytes;
            const auto start = Clock::now();
            const auto id = upload.backend.upload ?
                upload.backend.upload(upload.backend.user, bitmap) : ++upload.next;
            if (upload.measured) upload.measured->add(start,count,bytes);
            return id;
        },
        [](void* user, ImTextureID id) noexcept {
            auto& upload = *static_cast<Upload*>(user);
            if (upload.backend.retire) upload.backend.retire(upload.backend.user, id);
        }};
    cache.setTextureBackend(callbacks);
    const std::string_view source = R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-linecap="round" stroke-width="1.8"><circle cx="12" cy="12" r="4"/><path d="M9 3h6l1 3 3 .5 2.5 4-2 2.5.5 3.5-4 3-3-1-3 1-4-3 .5-3.5-2-2.5 2.5-4L8 6z"/></svg>)";
    const auto document = lunasvg::Document::loadFromData(source.data(), source.size());
    const auto startFrame = [&] { ImGui::NewFrame(); ui.beginFrame(); };
    const auto endFrame = [&] { ui.endFrame(); ImGui::Render(); cache.finishFrame(); };

    constexpr int coldSamples = 81;
    constexpr int warmSamples = 121;
    Measurement parse;
    parse.samples.reserve(coldSamples);
    for (int sample = -10; sample < coldSamples; ++sample) {
        const auto count = allocations, bytes = allocatedBytes;
        const auto start = Clock::now();
        const auto handle = cache.load(source, {.mode = SvgMode::Monochrome});
        if (sample >= 0) parse.add(start,count,bytes);
        if (!cache.unload(handle)) throw std::runtime_error("SVG parse workload failed");
    }
    parse.print("svg_parse",1,10);
    std::array<SvgHandle, 10> icons;
    for (int i = 0; i < static_cast<int>(icons.size()); ++i) {
        const auto icon = std::string(R"(<svg viewBox="0 0 24 24"><circle cx="12" cy="12" fill="#29b4ef" r=")") +
            std::to_string(3+i) + R"("/><path d="m4 12 5 5 11-11" stroke="white" fill="none" stroke-width="1.8"/></svg>)";
        icons[i] = cache.load(icon, {.mode = SvgMode::Monochrome});
    }
    const auto repeated = cache.load(source, {.mode = SvgMode::Monochrome});
    for (int dpi : {100,125,150,175,200}) {
        const float density = dpi / 100.0f;
        ImGui::GetIO().DisplayFramebufferScale = {density,density};
        for (int size : {12,16,20,24,32,48,64,128,256}) {
            const auto suffix = "_" + std::to_string(size) + "px_" + std::to_string(dpi) + "dpi";
            const int pixels = (size*dpi + 99) / 100;
            const int bucket = pixels <= 64 ? pixels : ((pixels + 15) / 16) * 16;
            measure(("svg_raster" + suffix).c_str(),coldSamples,[&](int) {
                const auto bitmap = document->renderToBitmap(bucket,bucket);
                result = static_cast<float>(bitmap.width());
            },1,10);
            Measurement cold, texture;
            cold.samples.reserve(coldSamples);
            texture.samples.reserve(coldSamples);
            for (int sample = -10; sample < coldSamples; ++sample) {
                const auto temp = cache.load(source, {.mode = SvgMode::Monochrome});
                startFrame();
                const auto view = ui.foreground();
                const auto count = allocations, bytes = allocatedBytes;
                const auto start = Clock::now();
                upload.measured = sample >= 0 ? &texture : nullptr;
                view.svg(temp, {{10,10},{10.0f+size,10.0f+size}});
                if (sample >= 0) cold.add(start,count,bytes);
                upload.measured = nullptr;
                endFrame();
                if (!cache.unload(temp)) throw std::runtime_error("SVG cold workload failed");
            }
            if (texture.samples.size() != cold.samples.size())
                throw std::runtime_error("SVG cold workload missed its upload");
            cold.print(("svg_cold_draw" + suffix).c_str(),1,10);
            texture.print(("svg_upload" + suffix).c_str(),1,10);
            for (int count : {1,100,1000,5000}) for (bool mixed : {false,true}) {
                const auto name = std::string(mixed ? "svg_mixed" : "svg_repeat") +
                    suffix + "_" + std::to_string(count);
                Measurement warm;
                warm.samples.reserve(warmSamples);
                SvgCacheStats baseline{};
                int vertices = 0, indices = 0, commands = 0;
                for (int sample = -10; sample < warmSamples; ++sample) {
                    if (sample == 0) baseline = cache.stats();
                    startFrame();
                    const auto view = ui.foreground();
                    const auto countBefore = allocations, bytesBefore = allocatedBytes;
                    const auto start = Clock::now();
                    for (int i = 0; i < count; ++i) {
                        const float x = 10.0f + (i % 47) * 12, y = 10.0f + (i / 47 % 32) * 12;
                        view.svg(mixed ? icons[i % icons.size()] : repeated, {{x,y},{x+size,y+size}});
                    }
                    if (sample >= 0) warm.add(start,countBefore,bytesBefore);
                    endFrame();
                    if (sample == warmSamples - 1) {
                        const auto* data = ImGui::GetDrawData();
                        vertices = data->TotalVtxCount;
                        indices = data->TotalIdxCount;
                        for (const auto* list : data->CmdLists)
                            for (const auto& cmd : list->CmdBuffer)
                                commands += cmd.ElemCount != 0;
                    }
                }
                const auto stats = cache.stats();
                if (vertices != count*4 || indices != count*6 || stats.misses != baseline.misses ||
                    stats.hits - baseline.hits != std::uint64_t(count)*warmSamples)
                    throw std::runtime_error("SVG warm workload had unexpected draw data or misses");
                warm.print(name.c_str(),count,10);
                std::fprintf(stderr,"%s,hits=%llu,misses=%llu,draw_commands=%d,vertices=%d,indices=%d,textures=%zu,texture_payload_bytes=%zu\n",
                    name.c_str(),static_cast<unsigned long long>(stats.hits-baseline.hits),
                    static_cast<unsigned long long>(stats.misses-baseline.misses),commands,vertices,indices,
                    stats.textures,stats.textureBytes);
            }
        }
#ifdef AURELIA_BENCH_D3D11
        videoUsage(dpi);
#endif
    }
    ImGui::GetIO().DisplayFramebufferScale = {1,1};
    cache.setTextureBackend(callbacks, {.textures = 8});
    const auto before = cache.stats();
    for (int size = 128; size <= 384; ++size) {
        startFrame();
        ui.foreground().svg(repeated, {{10,10},{10.0f+size,10.0f+size}});
        endFrame();
    }
    const auto after = cache.stats();
    std::fprintf(stderr,"svg_resize,frames=257,rasterizations=%llu,evictions=%llu,textures=%zu,texture_payload_bytes=%zu\n",
        static_cast<unsigned long long>(after.rasterizations-before.rasterizations),
        static_cast<unsigned long long>(after.evictions-before.evictions),after.textures,after.textureBytes);
}
#endif

Aurelia::Layout::LayoutNode deepTree() {
    Aurelia::Layout::LayoutNode root{};
    root.id = 1;
    root.kind = Aurelia::Layout::NodeKind::Column;
    auto* node = &root;
    for (std::uint64_t i=2; i<=60; ++i) {
        node->children.resize(1);
        node = &node->children.front();
        node->id = i;
        node->kind = Aurelia::Layout::NodeKind::Column;
    }
    return root;
}

void benchmarkLayout() {
    const auto root = deepTree();
    const auto layout = [&](int) {
        result = static_cast<float>(Aurelia::Layout::layoutTree(root,{{0,0},{1280,720}}).nodes.size());
    };
    measure("clock_empty_sample",2400,[](int) {});
    measure("layout_depth_60",2400,layout);
    // Batch statistics describe per-call averages within batches.
    measure("layout_depth_60_batch16",300,layout,16);
}

#ifdef AURELIA_BENCH_PIPELINE
void benchmarkPipeline() {
    const auto root = deepTree();
    Aurelia::Layout::LayoutWorkspace workspace;
    Aurelia::Layout::TreeResult geometry;
    measure("layout_depth_60_reused",2400,[&](int) {
        Aurelia::Layout::layoutTree(root,{{0,0},{1280,720}},workspace,geometry);
        result = static_cast<float>(geometry.nodes.size());
    });
    measure("layout_depth_60_construct",2400,[](int) { result = static_cast<float>(deepTree().id); });

    Aurelia::AureliaContext ui;
    ui.initialize();
    ImGui::SetCurrentContext(ui.imguiContext());
    setIO();
    const auto draw = [](Aurelia::AureliaContext& frame) {
        frame.foreground().line({5,5},{200,200},IM_COL32_WHITE);
    };
    const auto submit = [](ImDrawData& data) { result = static_cast<float>(data.TotalVtxCount); };
    measure("frame_manual_hud",2400,[&](int) {
        ImGui::NewFrame();
        ui.frame([&] { draw(ui); });
        ImGui::Render();
        submit(*ImGui::GetDrawData());
    });
    measure("frame_managed_hud",2400,[&](int) { ui.renderFrame([] {},draw,submit); });
    ImGui::NewFrame();
    ui.beginFrame();
    measure("frame_info",2400,[&](int) { result = ui.frameInfo().deltaTime; },32);
    measure("draw_view",2400,[&](int) { result = static_cast<float>(ui.foreground().native().VtxBuffer.Size); },32);
    ui.endFrame();
    ImGui::Render();

    // Keep input and animation identical to isolate paint and DrawData costs.
    auto& io = ImGui::GetIO();
    io.DisplaySize = {900,45000};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
    std::vector<std::string> labels;
    for (int i=0; i<1000; ++i) labels.push_back("Widget " + std::to_string(i));
    const Aurelia::WindowOptions options{.bounds={{20,20},{880,44960}},.draggable=false};
    const auto widgets = [&](Aurelia::AureliaContext& frame) {
        frame.window("Paint isolation",options,[&] {
            frame.panel("Buttons",[&] {
                for (const auto& label : labels) (void)frame.button(label.c_str());
            });
        });
    };
    measure("paint_stock_1000",480,[&](int) { ui.renderFrame([] {},widgets,submit); });
    Aurelia::RendererRegistry withoutPaint{};
    withoutPaint.button = [](auto&,const auto&) {};
    ui.overrideRenderers(withoutPaint);
    measure("paint_control_no_button_geometry_1000",480,[&](int) { ui.renderFrame([] {},widgets,submit); });
}
#endif
}

void* operator new(std::size_t size) {
    record(size);
    if (void* p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc{};
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

void* operator new(std::size_t size, std::align_val_t alignment) {
    record(size);
    const auto align = static_cast<std::size_t>(alignment);
#ifdef _WIN32
    if (void* p = _aligned_malloc(size ? size : 1,align)) return p;
#else
    const auto remainder = size % align;
    if (size == 0) size = align;
    if (remainder != 0 && size <= static_cast<std::size_t>(-1) - (align-remainder))
        size += align-remainder;
    if (size % align == 0)
        if (void* p = std::aligned_alloc(align,size)) return p;
#endif
    throw std::bad_alloc{};
}
void operator delete(void* p, std::align_val_t) noexcept {
#ifdef _WIN32
    _aligned_free(p);
#else
    std::free(p);
#endif
}
void operator delete(void* p, std::size_t, std::align_val_t alignment) noexcept {
    ::operator delete(p,alignment);
}

#ifdef AURELIA_BENCH_D3D11
namespace {
void check(HRESULT hr) {
    if (FAILED(hr)) throw std::runtime_error("D3D11 hardware benchmark failed");
}
template<class T>
T readQuery(ID3D11DeviceContext* context, ID3D11Query* query) {
    T result{};
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    for (;;) {
        const auto status = context->GetData(query,&result,sizeof(result),D3D11_ASYNC_GETDATA_DONOTFLUSH);
        check(status);
        if (status == S_OK) return result;
        if (Clock::now() >= deadline) throw std::runtime_error("D3D11 query timeout");
        std::this_thread::yield();
    }
}
void benchmarkGpu(const char* shader) {
    using namespace Aurelia::Renderer::D3D11;
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
                           D3D11_SDK_VERSION,device.GetAddressOf(),nullptr,context.GetAddressOf()));
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=1920; desc.Height=1080;
    desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> scene;
    ComPtr<ID3D11RenderTargetView> target;
    check(device->CreateTexture2D(&desc,nullptr,scene.GetAddressOf()));
    check(device->CreateRenderTargetView(scene.Get(),nullptr,target.GetAddressOf()));
    const auto query = [&](D3D11_QUERY type) {
        D3D11_QUERY_DESC desc{type,0};
        ComPtr<ID3D11Query> result;
        check(device->CreateQuery(&desc,result.GetAddressOf()));
        return result;
    };
    constexpr int frames=480;
    for (const bool enabled : {false,true}) {
        BlurResources blur;
        std::string error;
        if (enabled && !blur.initialize(device.Get(),shader,error))
            throw std::runtime_error(error);
        struct Timing { ComPtr<ID3D11Query> begin, end; };
        std::vector<Timing> timings;
        for (int i=0; i<frames; ++i)
            timings.push_back({query(D3D11_QUERY_TIMESTAMP),query(D3D11_QUERY_TIMESTAMP)});
        const auto disjoint=query(D3D11_QUERY_TIMESTAMP_DISJOINT);
        const auto draw = [&] {
            const float color[]{.15f,.3f,.7f,1.f};
            context->ClearRenderTargetView(target.Get(),color);
            if (enabled && !blur.captureAndBlur(context.Get(),scene.Get(),{1920,1080},3.f,2,error))
                throw std::runtime_error(error);
        };
        for (int i=0; i<60; ++i) draw();
        Measurement cpu, gpu;
        cpu.samples.reserve(frames);
        gpu.samples.reserve(frames);
        context->Begin(disjoint.Get());
        for (auto& timing : timings) {
            context->End(timing.begin.Get());
            const auto count=allocations, bytes=allocatedBytes;
            const auto start=Clock::now();
            draw();
            cpu.add(start,count,bytes);
            context->End(timing.end.Get());
        }
        context->End(disjoint.Get());
        context->Flush();
        const auto retrievalStart=Clock::now();
        const auto frequency=readQuery<D3D11_QUERY_DATA_TIMESTAMP_DISJOINT>(context.Get(),disjoint.Get());
        if (frequency.Disjoint || !frequency.Frequency)
            throw std::runtime_error("D3D11 timestamps were disjoint");
        for (auto& timing : timings) {
            const auto begin=readQuery<UINT64>(context.Get(),timing.begin.Get());
            const auto end=readQuery<UINT64>(context.Get(),timing.end.Get());
            if (end < begin) throw std::runtime_error("D3D11 timestamps were reversed");
            gpu.samples.push_back(double(end-begin)*1e6/frequency.Frequency);
        }
        std::fprintf(stderr,"gpu_query_retrieve_batch_us_%s=%.3f\n",enabled?"blur":"clear",
            std::chrono::duration<double,std::micro>(Clock::now()-retrievalStart).count());
        cpu.print(enabled ? "d3d11_blur_cpu" : "d3d11_no_blur_cpu");
        gpu.print(enabled ? "d3d11_blur_gpu" : "d3d11_no_blur_gpu");
    }
}
}
#endif

#ifdef AURELIA_BENCH_NEXT
namespace {
void benchmarkNext() {
    using namespace Aurelia;
    std::fprintf(stderr,"response_bytes=%zu\n",sizeof(Response));
    for (int mode=0;mode<3;++mode) {
        Context ui;
        ui.initialize();
        ImGui::SetCurrentContext(ui.imguiContext());
        setIO();
        std::vector<std::string> labels;
        for (int i=0;i<100;++i) labels.push_back("Button "+std::to_string(i));
        const WindowOptions options{.bounds={{25,25},{1200,685}},.draggable=false};
        const auto body = [&] {
            float sum = 0;
            for (const auto& label : labels) sum += ui.button(label.c_str()).visible ? 1.0f : 0.0f;
            result = sum;
        };
        measure(std::array{"next_begin_end","next_raii","next_callback"}[mode],600,[&](int) {
            ImGui::NewFrame();
            if (mode == 0) {
                ui.beginFrame();
                if (ui.beginWindow("Workloads",options)) {
                    if (ui.beginPanel("Host")) body();
                    ui.endPanel();
                }
                ui.endWindow();
                ui.endFrame();
            } else if (mode == 1) {
                auto frame=ui.frame();
                if (auto window=ui.window("Workloads",options); window)
                    if (auto panel=ui.panel("Host"); panel) body();
            } else {
                ui.frame([&] { ui.window("Workloads",options,[&] { ui.panel("Host",body); }); });
            }
            ImGui::Render();
        });
    }

    Context ui;
    ui.initialize();
    ImGui::SetCurrentContext(ui.imguiContext());
    setIO();
    const WindowOptions options{.bounds={{25,25},{1200,685}},.draggable=false};
    const auto frame = [&](auto body) {
        ImGui::NewFrame();
        ui.frame([&] { ui.window("Workloads",options,[&] { ui.panel("Host",body); }); });
        ImGui::Render();
    };
    static constexpr SelectItem<int> choices[]{{1,"One"},{2,"Two"},{3,"Three"}};
    int selected=2;
    for (const bool span : {false,true}) {
        measure(span?"next_select_span_200":"next_select_list_200",600,[&](int) {
            frame([&] {
                for (std::uint64_t i=0;i<200;++i) ui.id(i,[&] {
                    if (span) ui.select("Quality",selected,choices);
                    else ui.select("Quality",selected,{{1,"One"},{2,"Two"},{3,"Three"}});
                });
            });
        });
    }
    for (const bool constrained : {false,true}) {
        measure(constrained?"next_slot_rows_100":"next_flow_rows_100",600,[&](int) {
            frame([&] {
                for (std::uint64_t i=0;i<100;++i) ui.id(i,[&] {
                    if (constrained)
                        ui.row({.gap=6,.height=32},{Size::fill(),Size::fixed(120)},[&] {
                            ui.cell(1,[&] { ui.button("Right"); });
                            ui.cell(0,[&] { ui.button("Left"); });
                        });
                    else
                        ui.row({.gap=6},[&] { ui.button("Right"); ui.button("Left"); });
                });
            });
        });
    }
    measure("next_metrics_1000",600,[&](int) {
        frame([&] {
            float sum = 0.0f;
            for (int i=0;i<1000;++i) {
                sum += ui.measureText("Preference description",{.wrapWidth=125}).y;
                sum += ui.measureButton("Apply").y;
            }
            result = sum;
        });
    });
}
}
#endif

int main(int argc, char** argv) {
    struct RawFile {
        ~RawFile() { if (rawSamples) std::fclose(rawSamples); }
    } rawFile;
    if (const char* path = std::getenv("AURELIA_BENCH_RAW")) {
        rawSamples = std::fopen(path,"w");
        if (!rawSamples) return 1;
        std::fputs("scenario,index,us_per_call,batch\n",rawSamples);
    }
#ifndef AURELIA_BENCH_ALLOCATIONS
    std::fputs("allocation_counters=disabled\n",stderr);
#endif
    std::puts("scenario,mean_us,median_us,p95_us,p99_us,allocations,bytes,samples,batch,warmup,stddev_us,timed_seconds,p90_us,min_us,max_us");
    if (argc == 2 && std::string_view(argv[1]) == "--render-hot-path") {
        ImGui::SetAllocatorFunctions(imguiAlloc,imguiFree);
        benchmarkRenderHotPath();
        return 0;
    }
    if (argc == 2 && (std::string_view(argv[1]) == "--virtual" || std::string_view(argv[1]) == "--inspector")) {
        ImGui::SetAllocatorFunctions(imguiAlloc,imguiFree);
        benchmarkProductivity(std::string_view(argv[1]) == "--inspector");
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--workspace") {
        ImGui::SetAllocatorFunctions(imguiAlloc,imguiFree);
        benchmarkWorkspace();
        printWorkingSet();
        return 0;
    }
#ifdef AURELIA_BENCH_SVG
    if (argc == 2 && std::string_view(argv[1]) == "--svg-clip") {
        ImGui::SetAllocatorFunctions(imguiAlloc,imguiFree);
        benchmarkSvgClip();
        return 0;
    }
    if (argc == 2 && (std::string_view(argv[1]) == "--svg" || std::string_view(argv[1]) == "--svg-warp")) {
        ImGui::SetAllocatorFunctions(imguiAlloc,imguiFree);
        benchmarkSvg(std::string_view(argv[1]) == "--svg-warp");
        printWorkingSet();
        return 0;
    }
#endif
#ifdef AURELIA_BENCH_PIPELINE
    if (argc == 2 && std::string_view(argv[1]) == "--pipeline") {
        ImGui::SetAllocatorFunctions(imguiAlloc,imguiFree);
        benchmarkPipeline();
        printWorkingSet();
        return 0;
    }
#endif
    if (argc == 2 && std::string_view(argv[1]) == "--layout") {
        benchmarkLayout();
        printWorkingSet();
        return 0;
    }
#ifdef AURELIA_BENCH_D3D11
    const bool mixed = argc == 3 && std::string_view(argv[1]) == "--mixed";
    if ((argc == 2 && std::string_view(argv[1]) != "--next") ||
        (argc == 3 && std::string_view(argv[1]) == "--gpu")) {
        benchmarkGpu(argv[argc-1]);
        printWorkingSet();
        return 0;
    }
#endif
    ImGui::SetAllocatorFunctions(imguiAlloc,imguiFree);
#ifdef AURELIA_BENCH_NEXT
    if (argc == 2 && std::string_view(argv[1]) == "--next") { benchmarkNext(); return 0; }
#endif
    for (int widgets : {100,500,1000,5000}) {
        for (bool moving : {false,true}) {
            Aurelia::AnimationStore store;
            const auto name = std::string(moving ? "spring_moving_" : "spring_idle_") + std::to_string(widgets);
            measure(name.c_str(),1200,[&](int frame) {
                store.beginFrame(1.0f/60);
                float total = 0;
                for (int i=0; i<widgets; ++i)
                    total += store.animate<Aurelia::Spring>(Aurelia::WidgetID{static_cast<ImGuiID>(i+1)},
                        "long_named_animation_property", moving && (frame/30)%2 ? 1.0f : 0.0f);
                result = total;
            });
        }

        Aurelia::AureliaContext ui;
        ui.initialize();
        ImGui::SetCurrentContext(ui.imguiContext());
        setIO();
        std::vector<std::string> labels;
        for (int i=0; i<widgets; ++i) labels.push_back("Widget " + std::to_string(i));
        for (const bool allVisible : {false,true}) {
            auto& io = ImGui::GetIO();
            const float bottom = allVisible ? 160.0f + 44.0f * ((widgets+3)/4) : 700.0f;
            io.DisplaySize.y = bottom + 20.0f;
            io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
            const auto name = std::string(allVisible ? "ui_visible_" : "ui_clipped_") + std::to_string(widgets);
            int visible = 0;
            const auto draw = [&](bool validate) {
                ImGui::NewFrame();
                ui.beginFrame();
                for (int w=0; w<4; ++w) {
                    const auto title = std::array{"First","Second","Third","Fourth"}[w];
                    Aurelia::WindowOptions options{};
                    const float x = static_cast<float>(w*310);
                    options.bounds = {{x,10},{x+300,bottom}};
                    if (ui.beginWindow(title, options)) {
                        if (ui.beginPanel("Panel")) {
                            for (int i=w; i<widgets; i+=4) {
                                (void)ui.button(labels[i].c_str());
                                if (validate && ImGui::IsItemVisible()) ++visible;
                            }
                        }
                        ui.endPanel();
                    }
                    ui.endWindow();
                }
                ui.endFrame();
                ImGui::Render();
            };
            draw(false);
            draw(true);
            const auto* data = ImGui::GetDrawData();
            int commands = 0;
            for (const auto* list : data->CmdLists)
                for (const auto& command : list->CmdBuffer)
                    if (command.ElemCount || command.UserCallback) ++commands;
            std::fprintf(stderr,"%s: commands=%d vertices=%d indices=%d\n",
                         name.c_str(),commands,data->TotalVtxCount,data->TotalIdxCount);
            if ((allVisible && visible != widgets) || (!allVisible && widgets >= 500 && visible*2 >= widgets)) {
                std::fprintf(stderr,"%s: unexpected visibility %d/%d\n",name.c_str(),visible,widgets);
                return 1;
            }
            std::fprintf(stderr,"%s: visible=%d/%d\n",name.c_str(),visible,widgets);
            measure(name.c_str(), 900, [&](int) { draw(false); }, 1, 120);
        }
    }
    benchmarkLayout();
    Aurelia::AureliaContext context;
    context.initialize();
    ImGui::SetCurrentContext(context.imguiContext());
    setIO();
    measure("ui_hidden",1200,[&](int) {
        ImGui::NewFrame();
        context.beginFrame();
        context.endFrame();
        ImGui::Render();
    });
    measure("context_cycle",1200,[&](int) {
        Aurelia::AureliaContext ui;
        ui.initialize();
        ui.shutdown();
    });
#ifdef AURELIA_BENCH_D3D11
    if (mixed) benchmarkGpu(argv[2]);
#endif
    printWorkingSet();
}
