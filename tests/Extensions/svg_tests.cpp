#include <aurelia.hpp>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace aurelia;

namespace {
constexpr std::string_view wide = R"(<svg viewBox="0 0 20 10" color="#ff4000"><rect x="2" y="2" width="16" height="6" fill="currentColor" opacity=".5"/></svg>)";
constexpr std::string_view square = R"(<svg viewBox="0 0 20 20"><path d="M3 11l5 5L17 5" fill="none" stroke="#00F" stroke-width="2"/></svg>)";
constexpr Rect area{{10, 10}, {30, 30}};

struct Backend {
    int uploads = 0, releases = 0, width = 0, height = 0;
    bool fail = false, readPixels = true;
    ImTextureID next = 100;
    std::vector<std::byte> rgba;
    std::vector<ImTextureID> live;

    SvgTextureBackend callbacks() {
        return {this,
            [](void* state, SvgBitmap bitmap) noexcept -> ImTextureID {
                auto& self = *static_cast<Backend*>(state);
                ++self.uploads;
                assert(bitmap.stride == bitmap.width * 4);
                assert(bitmap.rgba.size() == std::size_t(bitmap.stride) * bitmap.height);
                self.width = bitmap.width;
                self.height = bitmap.height;
                if (self.fail) return ImTextureID_Invalid;
                if (self.readPixels) self.rgba.assign(bitmap.rgba.begin(), bitmap.rgba.end());
                self.live.push_back(++self.next);
                return self.next;
            },
            [](void* state, ImTextureID id) noexcept {
                auto& self = *static_cast<Backend*>(state);
                const auto it = std::find(self.live.begin(), self.live.end(), id);
                assert(it != self.live.end());
                self.live.erase(it);
                ++self.releases;
            }};
    }

    int channel(int x, int y, int ch) const {
        return std::to_integer<int>(rgba.at((y * width + x) * 4 + ch));
    }
};

void setup(AureliaContext& ui) {
    ImGui::SetCurrentContext(ui.imguiContext());
    auto& io = ImGui::GetIO();
    io.DisplaySize = {300, 250};
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
}

template<class F> void frame(AureliaContext& ui, F&& body) {
    ui.renderFrame([] {}, [&](AureliaContext&) { body(); }, [](ImDrawData&) {});
    ui.svg().finishFrame();
}

template<class E, class F> void throws(F&& fn) {
    try { fn(); } catch (const E&) { return; }
    assert(false);
}

void pixelsAndDpi() {
    Backend backend;
    AureliaContext ui;
    ui.initialize();
    setup(ui);
    auto& cache = ui.svg();
    cache.setTextureBackend(backend.callbacks());
    assert(!cache.load(""));
    assert(!cache.load("<svg/>"));
    assert(!cache.load("<svg"));
    assert(!cache.load("<svg><rect></svg>"));
    assert(!cache.load("<svg><rect width='20' height='20'/>"));
    assert(!cache.load("<svg><rect width=20 /></svg>"));
    assert(!cache.load(std::string(1024*1024 + 1, 'x')));
    assert(!cache.load(std::string_view("<svg>\0</svg>", 12)));
    assert(!cache.load(R"(<svg width="10000001" height="10"><rect width="10" height="10"/></svg>)"));
    auto color = cache.load(std::as_bytes(std::span(wide)));
    auto mask = cache.load(wide, {.mode = SvgMode::Monochrome});
    assert(color && mask && cache.stats().assets == 2);
    std::optional<DrawView> stale;
    frame(ui, [&] {
        const auto view = ui.foreground();
        stale = view;
        view.svg(color, area);
        const auto& list = view.native();
        assert(list.VtxBuffer.Size == 4 && list.IdxBuffer.Size == 6);
        assert(list.VtxBuffer[0].pos.x == 10 && list.VtxBuffer[0].pos.y == 15);
        assert(list.VtxBuffer[2].pos.x == 30 && list.VtxBuffer[2].pos.y == 25);
        assert(backend.width == 20 && backend.height == 10);
        assert(backend.channel(10,5,0) == 255 && backend.channel(10,5,2) == 0);
        assert(backend.channel(10,5,1) >= 62 && backend.channel(10,5,1) <= 66);
        assert(backend.channel(10,5,3) >= 126 && backend.channel(10,5,3) <= 129);
        assert(backend.channel(1,5,3) == 0 && backend.channel(1,5,0) == 255);
        assert(backend.channel(0,0,3) == 0 && backend.channel(0,0,0) == 0);
        DrawTo(view.native(), mask, area, IM_COL32(6, 7, 8, 90));
        assert(backend.uploads == 2);
        assert(backend.channel(0,0,0) == 255 && backend.channel(0,0,3) == 0);
        assert(backend.channel(10,5,0) == 255 && backend.channel(10,5,1) == 255);
        assert(backend.channel(10,5,2) == 255 && backend.channel(10,5,3) >= 126);
        assert(list.VtxBuffer[4].col == IM_COL32(6, 7, 8, 90));
        view.svg(mask, area, IM_COL32(200, 100, 50, 200));
        view.svg(mask, {{500,500},{520,520}});
        view.svg(mask, area, IM_COL32(1,2,3,0));
        assert(backend.uploads == 2 && list.VtxBuffer.Size == 12);
        auto nan = std::numeric_limits<float>::quiet_NaN();
        throws<std::invalid_argument>([&] { view.svg(mask, {{nan,0},{1,1}}); });
        throws<std::logic_error>([&] { cache.finishFrame(); });
    });
    throws<std::logic_error>([&] { stale->svg(mask, area); });
    const auto icon = cache.load(square);
    constexpr float densities[] = {1,1.25f,1.5f,1.75f,2};
    for (int i = 0; i < 5; ++i) {
        ImGui::GetIO().DisplayFramebufferScale = {densities[i], densities[i]};
        frame(ui, [&] { ui.foreground().svg(icon, area); });
        assert(backend.width == 20 + i*5 && backend.height == backend.width);
    }
    assert(cache.stats().hits == 1 && cache.stats().rasterizations == 7);
    ui.shutdown();
    assert(!color && !mask && !icon && backend.live.empty());
}

void blockedResources() {
    const char* file = "aurelia-svg-resource-test.ppm";
    {
        std::ofstream image(file, std::ios::binary);
        image << "P6\n1 1\n255\n";
        image.write("\xff\x40\x80", 3);
        assert(image.good());
    }
    Backend backend;
    AureliaContext ui;
    ui.initialize();
    setup(ui);
    ui.svg().setTextureBackend(backend.callbacks());
    const auto external = ui.svg().load(R"(<svg viewBox="0 0 10 10"><image href="aurelia-svg-resource-test.ppm" width="10" height="10"/></svg>)");
    const auto embedded = ui.svg().load(R"(<svg viewBox="0 0 10 10"><image href="data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jUscAAAAASUVORK5CYII=" width="10" height="10"/></svg>)");
    assert(external && embedded);
    for (const auto* handle : {&external, &embedded}) {
        frame(ui, [&] { ui.foreground().svg(*handle, area); });
        assert(backend.channel(10,10,3) == 0);
    }
    assert(std::remove(file) == 0);
}

void cacheLifetime() {
    Backend first, second;
    AureliaContext ui;
    ui.initialize();
    setup(ui);
    auto& cache = ui.svg();
    cache.setTextureBackend(first.callbacks(), {.textures = 2, .textureBytes = 4000});
    auto a = cache.load(square);
    auto b = cache.load(wide);
    auto c = cache.load(square);
    frame(ui, [&] {
        const auto view = ui.foreground();
        view.svg(a, area);
        view.svg(b, area);
        view.svg(c, area);
        assert(first.uploads == 2 && first.releases == 0);
        assert(!cache.replace(a, "bad"));
        assert(cache.replace(a, wide));
        view.svg(a, area);
        assert(first.uploads == 2 && first.releases == 0);
        throws<std::logic_error>([&] { cache.setTextureBackend(second.callbacks()); });
    });
    assert(first.releases == 1 && a);
    frame(ui, [&] { ui.foreground().svg(a, area); });
    const auto idB = first.live.front();
    frame(ui, [&] { ui.foreground().svg(c, area); });
    assert(first.uploads == 4 && first.releases == 2 && cache.stats().evictions == 1);
    assert(std::find(first.live.begin(), first.live.end(), idB) == first.live.end());
    frame(ui, [&] {
        ui.foreground().svg(c, area);
        assert(cache.unload(c) && !c);
        assert(first.releases == 2);
    });
    assert(first.releases == 3);
    second.fail = true;
    second.next = 300;
    cache.setTextureBackend(second.callbacks(), {.textures = 3, .textureBytes = 20 * 1024 * 1024});
    assert(first.live.empty());
    frame(ui, [&] {
        auto view = ui.foreground();
        view.svg(a, area);
        view.svg(a, area);
        assert(view.native().VtxBuffer.empty());
        assert(second.uploads == 1 && second.live.empty());
    });
    second.fail = false;
    second.readPixels = false;
    frame(ui, [&] {
        const auto view = ui.foreground();
        view.svg(a, area);
        view.svg(b, {{0,0},{1e25f,1e25f}});
    });
    assert(second.uploads == 2);
    // Keep the huge destination within the active clip at its fitted origin.
    frame(ui, [&] { ui.foreground().svg(b, {{0,0},{1e25f,5e24f}}); });
    assert(second.width == 2048 && second.height == 1024);
    const int before = second.uploads;
    for (int width = 128; width <= 384; ++width) {
        frame(ui, [&] { ui.foreground().svg(a, {{0,0},{float(width),float(width)}}); });
        assert(cache.stats().textures <= 3);
        assert(cache.stats().textureBytes <= 20 * 1024 * 1024);
    }
    assert(second.uploads - before <= 34);
    ui.shutdown();
    assert(!a && !b && second.live.empty());
    ui.initialize();
    setup(ui);
    frame(ui, [&] { ui.foreground().svg(a, area); });
    assert(ui.svg().stats().assets == 0);
}

void originalColorAndAdmission() {
    Backend backend;
    AureliaContext ui;
    ui.initialize();
    setup(ui);
    auto& cache = ui.svg();
    const auto color = cache.load(R"(<svg viewBox="0 0 4 5">
      <rect width="2" height="5" fill="blue"/>
      <rect x="2" width="2" height="1" fill="red" opacity=".1"/>
      <rect x="2" y="1" width="2" height="1" fill="lime" opacity=".1"/>
      <rect x="2" y="2" width="2" height="1" fill="white" opacity=".1"/>
      <rect x="2" y="3" width="2" height="1" fill="black" opacity=".1"/>
      <rect x="2" y="4" width="2" height="1" fill="blue" opacity=".1"/>
    </svg>)");
    cache.setTextureBackend(backend.callbacks());
    frame(ui, [&] { ui.foreground().svg(color, {{0,0},{4,5}}); });
    constexpr int expected[5][3] = {{255,0,0},{0,255,0},{255,255,255},{0,0,0},{0,0,255}};
    for (int y = 0; y < 5; ++y) {
        assert(backend.channel(2,y,3) == 25);
        for (int c = 0; c < 3; ++c) assert(backend.channel(2,y,c) == expected[y][c]);
    }
    cache.setTextureBackend(backend.callbacks(), {.textures=3,.textureBytes=2000});
    const auto large = cache.load(square), small = cache.load(square), missed = cache.load(square);
    constexpr Rect smallArea{{0,0},{10,10}};
    frame(ui, [&] {
        ui.foreground().svg(large, area);
        ui.foreground().svg(small, smallArea);
    });
    const auto before = cache.stats();
    const int retired = backend.releases;
    frame(ui, [&] {
        auto view = ui.foreground();
        view.svg(large, area);
        view.svg(missed, {{0,0},{15,15}});
        view.svg(small, smallArea);
    });
    assert(cache.stats().uploads == before.uploads && backend.releases == retired);
    assert(cache.stats().textureBytes == 2000);
    backend.fail = true;
    frame(ui, [&] {
        auto view = ui.foreground();
        for (int i=0; i<20; ++i) {
            const float size = i%2 ? 20.0f : 21.0f;
            view.svg(missed, {{0,0},{size,size}});
        }
    });
    assert(cache.stats().uploads == before.uploads + 2 && backend.releases == retired);
    assert(cache.stats().textureBytes == 2000);
    backend.fail = false;
    frame(ui, [&] { ui.foreground().svg(missed, area); });
    assert(cache.stats().uploads == before.uploads + 3);
}

void discardedManagedPins() {
    Backend backend;
    AureliaContext ui;
    ui.initialize();
    setup(ui);
    auto& cache = ui.svg();
    cache.setTextureBackend(backend.callbacks(), {.textures=1});
    const auto first = cache.load(square), second = cache.load(square);
    auto abortBuild = [&] {
        throws<int>([&] {
            ui.renderFrame([] {}, [&](auto& f) {
                f.foreground().svg(first, area);
                throw 1;
            }, [](ImDrawData&) { assert(false); });
        });
    };
    throws<int>([&] {
        ui.renderFrame([] { throw 1; }, [](auto&) {}, [](ImDrawData&) {});
    });
    abortBuild();
    frame(ui, [&] {
        auto view = ui.foreground();
        view.svg(second, area);
        assert(view.native().VtxBuffer.Size == 4);
    });
    throws<int>([&] {
        ui.renderFrame([] {}, [&](auto& f) { f.foreground().svg(first, area); },
            [](ImDrawData& data) { assert(data.TotalVtxCount == 4); throw 1; });
    });
    abortBuild();
    throws<std::logic_error>([&] { cache.setTextureBackend({}); });
    cache.finishFrame();
    cache.finishFrame();
    cache.setTextureBackend({});
    assert(backend.live.empty());
}

void borrowedAndWidgets() {
    Backend backend;
    auto* native = ImGui::CreateContext();
    {
        AureliaContext ui(native);
        AureliaContext other(native);
        setup(ui);
        ui.svg().setTextureBackend(backend.callbacks());
        other.svg().setTextureBackend(backend.callbacks());
        const auto icon = ui.svg().load(square);
        auto foreign = other.svg().load(wide);
        frame(ui, [&] {
            ui.foreground().svg(foreign, area);
            assert(backend.uploads == 0);
            ImGui::SetNextWindowPos({0,0});
            ImGui::SetNextWindowSize({280,230});
            ImGui::Begin("Widget host");
            ui.panel("Icons", [&] {
                ui.icon(icon, {.size = {16,16}});
                const auto button = ui.iconButton("Settings", icon);
                assert(button.visible && button.id && !button.clicked);
                assert(ui.draw().native().VtxBuffer.back().col == IM_COL32_WHITE);
                const auto disabled = ui.iconButton("Disabled", icon, {.button = {.disabled = true}});
                assert(disabled.visible && disabled.id && !disabled.clicked);
                assert(ui.draw().native().VtxBuffer.back().col == IM_COL32(255,255,255,140));
            });
            ImGui::End();
        });
        assert(backend.uploads >= 2);
        ui.shutdown();
        assert(!icon && foreign && backend.live.empty());
        assert(ImGui::GetCurrentContext() == native);
        other.shutdown();
        assert(!foreign);
    }
    ImGui::DestroyContext(native);
}
}

int main() {
    pixelsAndDpi();
    blockedResources();
    cacheLifetime();
    originalColorAndAdmission();
    discardedManagedPins();
    borrowedAndWidgets();
}
