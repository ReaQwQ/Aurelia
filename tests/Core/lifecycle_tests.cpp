#include <aurelia.hpp>
#include <cassert>
#include <limits>
#include <new>
#include <stdexcept>

namespace {
void configureFrame() {
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {800, 600};
    io.DeltaTime = 1.0f / 60;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    ImGui::NewFrame();
}
}

int main() {
    auto* host = ImGui::CreateContext();
    Aurelia::AureliaContext context;
    ImGuiMemAllocFunc allocate = nullptr;
    ImGuiMemFreeFunc free = nullptr;
    void* allocatorData = nullptr;
    ImGui::GetAllocatorFunctions(&allocate, &free, &allocatorData);
    ImGui::SetAllocatorFunctions(
        [](std::size_t, void*) -> void* { throw std::bad_alloc{}; },
        [](void*, void*) {}, nullptr);
    try {
        context.initialize();
        assert(false);
    } catch (const std::bad_alloc&) {}
    ImGui::SetAllocatorFunctions(allocate, free, allocatorData);
    assert(!context.imguiContext());
    assert(ImGui::GetCurrentContext() == host);
    context.initialize();
    assert(context.ownsImGuiContext());
    assert(ImGui::GetCurrentContext() == host);
    try {
        context.initialize(host);
        assert(false);
    } catch (const std::logic_error&) {}
    assert(context.ownsImGuiContext());
    ImGui::SetCurrentContext(context.imguiContext());
    context.notify("Before NewFrame");
    assert(context.notifications().entries().size() == 1);
    configureFrame();

    Aurelia::WindowOptions window{};
    window.bounds = {{50, 50}, {500, 400}};
    Aurelia::Theme theme = context.theme();
    theme.metrics.paddingX = 20;
    context.setTheme(theme);
    theme.typography.body = std::numeric_limits<float>::quiet_NaN();
    try {
        context.setTheme(theme);
        assert(false);
    } catch (const std::invalid_argument&) {}
    assert(context.theme().metrics.paddingX == 20);

    Aurelia::RendererRegistry renderers{};
    renderers.window = [](auto&, const auto&) { throw std::runtime_error("window"); };
    context.setRenderers(renderers);
    try {
        Aurelia::AureliaContext::FrameScope frame(context);
        Aurelia::AureliaContext::WindowScope scope(context, "window", window);
        assert(false);
    } catch (const std::runtime_error&) {}
    assert(Aurelia::GetContext() == nullptr);

    renderers = {};
    renderers.panel = [](auto&, const auto&) { throw std::runtime_error("panel"); };
    context.setRenderers(renderers);
    try {
        Aurelia::AureliaContext::FrameScope frame(context);
        Aurelia::AureliaContext::WindowScope scope(context, "window", window);
        Aurelia::AureliaContext::PanelScope panel(context, "panel");
        assert(false);
    } catch (const std::runtime_error&) {}
    assert(Aurelia::GetContext() == nullptr);
    Aurelia::RendererRegistry replacement{};
    replacement.panel = [&context](auto&, const auto&) {
        context.overrideRenderers({});
    };
    context.setRenderers(replacement);
    try {
        Aurelia::AureliaContext::FrameScope frame(context);
        Aurelia::AureliaContext::WindowScope scope(context, "window", window);
        Aurelia::AureliaContext::PanelScope panel(context, "panel");
        assert(false);
    } catch (const std::logic_error&) {}
    assert(Aurelia::GetContext() == nullptr);
    context.setRenderers({});

    try {
        Aurelia::AureliaContext::FrameScope frame(context);
        Aurelia::AureliaContext::WindowScope scope(context, "window", window);
        Aurelia::AureliaContext::PanelScope panel(context, "panel");
        Aurelia::AureliaContext::PanelScope nested(context, "nested");
        throw std::runtime_error("unwind scopes");
    } catch (const std::runtime_error&) {}
    ImGui::Render();
    ImGui::SetCurrentContext(host);
    context.shutdown();
    context.shutdown();
    assert(ImGui::GetCurrentContext() == host);
    context.initialize(host);
    assert(!context.ownsImGuiContext());
    assert(context.notifications().entries().empty());
    assert(context.theme().metrics.paddingX == 20);
    configureFrame();
    {
        Aurelia::AureliaContext temporary(host);
        temporary.beginFrame();
    }
    assert(Aurelia::GetContext() == nullptr);
    {
        Aurelia::AureliaContext::FrameScope frame(context);
    }
    context.shutdown();
    ImGui::Render();
    assert(ImGui::GetCurrentContext() == host);
    context.initialize(host);
    configureFrame();
    {
        Aurelia::AureliaContext::FrameScope frame(context);
        Aurelia::AureliaContext::WindowScope windowScope(context,"cancel window",window);
        Aurelia::AureliaContext::PanelScope panelScope(context,"cancel panel");
        context.shutdown();
        context.initialize(host);
        context.beginFrame();
    }
    assert(Aurelia::GetContext() == &context);
    context.endFrame();
    ImGui::Render();
    context.shutdown();
    ImGui::DestroyContext(host);
}
